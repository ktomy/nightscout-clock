#!/usr/bin/env python3
"""Installs Nightscout Clock on an Ulanzi TC002 over WiFi, or puts Ulanzi's firmware back.

    python3 install.py                 installs on the clock at uclock.lan
    python3 install.py 192.168.1.50    installs on the clock at this address
    python3 install.py --restore       puts back the firmware from before the installation

The clock and this computer have to be in the same network. Needs Python 3.8 and nothing else. It talks
to the clock's ADB service, which Ulanzi's firmware and NSClock both have running.
"""

import argparse
import hashlib
import json
from pathlib import Path
import socket
import struct
import sys
import time
import urllib.request

PORT = 5555
DIRECTORY = "/tmp/nsclock-install"


class InstallError(Exception):
    pass


class Adb:
    """The parts of the Android Debug Bridge protocol that running a command and sending a file take."""

    MAX_DATA = 4096

    def __init__(self, host):
        self.socket = socket.create_connection((host, PORT), timeout=10)
        self.next_id = 1
        self._send(b"CNXN", 0x01000000, self.MAX_DATA, b"host::\0")
        command, _, max_data, _ = self._receive()
        if command != b"CNXN":
            raise InstallError("The clock asks for a permission that this script cannot give")
        self.max_data = min(max_data, self.MAX_DATA)

    def close(self):
        self.socket.close()

    def _send(self, command, first, second, data=b""):
        magic = struct.unpack("<I", command)[0] ^ 0xFFFFFFFF
        self.socket.sendall(struct.pack("<4sIIIII", command, first, second, len(data),
                                        sum(data) & 0xFFFFFFFF, magic) + data)

    def _read(self, size):
        data = b""
        while len(data) < size:
            piece = self.socket.recv(size - len(data))
            if not piece:
                raise ConnectionError("The clock closed the connection")
            data += piece
        return data

    def _receive(self):
        command, first, second, size, _, _ = struct.unpack("<4sIIIII", self._read(24))
        return command, first, second, self._read(size)

    def _open(self, service):
        own = self.next_id
        self.next_id += 1
        self._send(b"OPEN", own, 0, service.encode() + b"\0")
        while True:
            command, other, to, _ = self._receive()
            if to == own:
                if command != b"OKAY":
                    raise InstallError(f"The clock refused {service.split(':')[0]}")
                return own, other

    def run(self, command, show=None, timeout=30):
        """Runs a command and returns what it prints. `show` gets that line by line as it comes, and
        returns True when the rest does not matter."""
        self.socket.settimeout(timeout)
        own, other = self._open("shell:" + command)
        output = b""
        shown = 0
        try:
            while True:
                kind, sender, to, data = self._receive()
                if to != own:
                    continue
                if kind == b"WRTE":
                    self._send(b"OKAY", own, sender)
                    output += data
                    while show and b"\n" in output[shown:]:
                        end = output.index(b"\n", shown) + 1
                        if show(output[shown:end].decode(errors="replace").strip()):
                            return ""
                        shown = end
                elif kind == b"CLSE":
                    self._send(b"CLSE", own, other)
                    break
        except (ConnectionError, socket.timeout):
            if not show:
                raise
        return output.decode(errors="replace").replace("\r\n", "\n")

    def _quit_sync(self, own, other):
        # The clock's side has to be the one that closes: it drops the whole connection otherwise.
        self._send(b"WRTE", own, other, b"QUIT" + struct.pack("<I", 0))
        while True:
            kind, _, to, _ = self._receive()
            if to == own and kind == b"CLSE":
                self._send(b"CLSE", own, other)
                return

    def push(self, data, path, mode=0o755):
        self.socket.settimeout(30)
        own, other = self._open("sync:")
        target = f"{path},{mode | 0o100000}".encode()
        stream = b"SEND" + struct.pack("<I", len(target)) + target
        for at in range(0, len(data), 65536):
            piece = data[at:at + 65536]
            stream += b"DATA" + struct.pack("<I", len(piece)) + piece
        stream += b"DONE" + struct.pack("<I", int(time.time()))
        answer = b""
        for at in range(0, len(stream), self.max_data):
            self._send(b"WRTE", own, other, stream[at:at + self.max_data])
            while True:
                kind, _, to, received = self._receive()
                if to == own and kind == b"OKAY":
                    break
                if to == own and kind == b"WRTE":
                    answer += received
                    self._send(b"OKAY", own, other)
                if to == own and kind == b"CLSE":
                    raise InstallError(f"The clock did not take the file: {answer[8:].decode(errors='replace')}")
        while len(answer) < 8:
            kind, _, to, received = self._receive()
            if to == own and kind == b"WRTE":
                answer += received
                self._send(b"OKAY", own, other)
            elif to == own and kind == b"CLSE":
                break
        self._quit_sync(own, other)
        if answer[:4] != b"OKAY":
            raise InstallError(f"The clock did not take the file: {answer[8:].decode(errors='replace')}")

    def pull(self, path):
        """The contents of a file."""
        own, other = self._open("sync:")
        self._send(b"WRTE", own, other, b"RECV" + struct.pack("<I", len(path)) + path.encode())
        stream = b""
        data = b""
        while True:
            while len(stream) >= 8:
                kind, size = stream[:4], struct.unpack("<I", stream[4:8])[0]
                if kind == b"DONE":
                    self._quit_sync(own, other)
                    return data
                if kind != b"DATA":
                    raise InstallError(f"The clock has no file {path}")
                if len(stream) < 8 + size:
                    break
                data += stream[8:8 + size]
                stream = stream[8 + size:]
            kind, _, to, received = self._receive()
            if to == own and kind == b"WRTE":
                stream += received
                self._send(b"OKAY", own, other)
            elif to == own and kind == b"CLSE":
                raise InstallError(f"The clock did not send {path}")


def connect(host):
    try:
        # The clock takes one connection at a time, and needs a moment to see that the last one is over.
        for _ in range(5):
            try:
                return Adb(host)
            except ConnectionRefusedError:
                time.sleep(1)
        return Adb(host)
    except ConnectionRefusedError:
        raise InstallError(f"The clock at {host} refuses the connection. If another program on this "
                           "network uses ADB, end it with: adb disconnect") from None
    except socket.gaierror:
        raise InstallError(f"There is no {host} in this network. Give the clock's address, such as "
                           "192.168.1.50; your router lists it") from None
    except OSError as error:
        raise InstallError(f"The clock at {host} does not answer ({error}). Is it on, and in the same "
                           "network as this computer?") from None


def read_files(directory):
    """The files of the installation, checked against install.json."""
    description = json.loads((directory / "install.json").read_text())
    files = {}
    for name, digest in description["files"].items():
        data = (directory / name).read_bytes()
        if hashlib.sha256(data).hexdigest() != digest:
            raise InstallError(f"{name} is damaged; download the installation package again")
        files[Path(name).suffix] = data
    return description["version"], files[".bin"], files[".squashfs"]


def check_clock(adb):
    """Stops before anything is changed when this is not the clock, or not one with the known software."""
    facts = adb.run("getprop ro.product.model; getprop ro.firmware; cat /proc/mtd")
    if "Zkswe_SSD21X" not in facts or "ulanzi" not in facts:
        raise InstallError("This device is not an Ulanzi TC002")
    if '00800000 00010000 "res"' not in facts:
        raise InstallError("This TC002 has a flash layout that this version does not know")


def send_program(adb, program):
    adb.run(f"rm -r {DIRECTORY}; mkdir {DIRECTORY}")
    adb.push(program, f"{DIRECTORY}/nsclock")


def run_installer(adb, arguments):
    """Runs the part that works on the clock; it ends with the clock's restart."""
    lines = []

    def show(line):
        lines.append(line)
        print(f"  {line}")
        return line.startswith(("DONE", "FAILED"))

    adb.run(f"chmod 755 {DIRECTORY}/nsclock; {DIRECTORY}/nsclock {arguments}", show, timeout=180)
    if not any(line.startswith("DONE") for line in lines):
        raise InstallError(next((line for line in lines if line.startswith("FAILED")),
                                "The clock did not finish. Leave it on, and run this again"))


def is_nsclock(host):
    try:
        with urllib.request.urlopen(f"http://{host}/api/status", timeout=5) as answer:
            return "bgSource" in json.load(answer)
    except (OSError, ValueError):
        return False


def wait_until(condition, seconds):
    end = time.time() + seconds
    while time.time() < end:
        if condition():
            return True
        time.sleep(2)
    return False


def main():
    sys.stdout.reconfigure(line_buffering=True)
    parser = argparse.ArgumentParser(
        description=__doc__.split("\n\n")[0], epilog="Keep the clock on USB power while this runs.")
    parser.add_argument("address", nargs="?", default="uclock.lan",
                        help="the clock's IP address or name (default: %(default)s)")
    parser.add_argument("--restore", action="store_true",
                        help="put back the firmware that was on the clock before the installation")
    parser.add_argument("--files", type=Path, default=Path(__file__).resolve().parent,
                        help="the directory with install.json (default: where this script is)")
    options = parser.parse_args()
    host = options.address

    version, program, image = read_files(options.files)
    print(f"Connecting to {host}...")
    adb = connect(host)
    check_clock(adb)
    print("Sending the files...")
    send_program(adb, program)
    if options.restore:
        print("Putting the earlier firmware back. Do not switch the clock off.")
        run_installer(adb, "--restore")
        print("Done. Ulanzi's firmware starts in about half a minute.")
        return
    adb.push(image, f"{DIRECTORY}/image", 0o644)
    print(f"Installing Nightscout Clock {version}. Do not switch the clock off.")
    run_installer(adb, f"--install {DIRECTORY}/image {hashlib.sha256(image).hexdigest()}")
    adb.close()
    print("Waiting for the clock to start...")
    time.sleep(10)
    if wait_until(lambda: is_nsclock(host), 120):
        print(f"Done. Set the clock up at http://{host}/")
    else:
        print("Installed. The clock has not joined this network: when its display asks for it, join the\n"
              "WiFi network it names with a phone, and set the clock up at http://192.168.4.1/")


if __name__ == "__main__":
    try:
        main()
    except (InstallError, OSError) as error:
        sys.exit(f"ERROR: {error}")
