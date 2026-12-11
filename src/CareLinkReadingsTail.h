#ifndef CareLinkReadingsTail_h
#define CareLinkReadingsTail_h

// This header stays free of Arduino dependencies so that test/ can compile it on the host.

#include <cstddef>
#include <string>
#include <vector>

// CareLink's data answer has a day of readings, about 290 in its "sgs" array, of which the clock
// uses only the last hours. Parsed whole, they took about 30 KB of the heap while the TLS
// connection still held 40 KB, leaving less than 6 KB free. This passes the answer on unchanged
// except for that array, of which it keeps only the last elements, so the parser never sees the
// others. The readings are in time order, the newest last.
class CareLinkReadingsTail {
public:
    explicit CareLinkReadingsTail(size_t keep) : kept(keep) {}

    // Takes the next character of the answer and adds what can be passed on to out. Then, until
    // takeKept() returns false, the kept readings are still to be passed on.
    void put(char c, std::string& out) {
        while (takeKept(out)) {
        }
        if (inArray) {
            putInArray(c);
            return;
        }
        out += c;
        if (inString) {
            if (escaped) {
                escaped = false;
            } else if (c == '\\') {
                escaped = true;
            } else if (c == '"') {
                inString = false;
                afterString = true;
            } else if (lastString.size() <= KEY_LENGTH) {
                lastString += c;
            }
            return;
        }
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            return;
        }
        bool wasKey = afterColon;
        afterColon = afterString && c == ':' && lastString == KEY;
        afterString = false;
        if (c == '"') {
            inString = true;
            lastString.clear();
        } else if (wasKey && c == '[') {
            inArray = true;
            depth = 0;
            count = 0;
            next = 0;
            element.clear();
            if (elements.size() != kept) {
                elements.resize(kept);
            }
        }
    }

    // At the end of the answer: an array it cut off is passed on as it came, so the parser finds
    // the answer incomplete as it would have without this. Then call takeKept() as after put().
    void finish() {
        if (inArray) {
            keep();
            startPassingKept(false);
        }
    }

    // Adds the next of the kept readings to out, one at a time so that they are never all copied
    // at once, and returns false when there are none left.
    bool takeKept(std::string& out) {
        if (!passingKept) {
            return false;
        }
        if (passed < count) {
            if (passed > 0) {
                out += ',';
            }
            std::string& reading = elements[(next + kept - count + passed) % kept];
            out += reading;
            std::string().swap(reading);
            passed++;
            return true;
        }
        if (closeArray) {
            out += ']';
        }
        passingKept = false;
        count = 0;
        // The rest of the answer is parsed while this still exists: give the memory back now.
        std::vector<std::string>().swap(elements);
        std::string().swap(element);
        return closeArray;
    }

private:
    static constexpr const char* KEY = "sgs";
    static constexpr size_t KEY_LENGTH = 3;
    size_t kept;

    // Outside the array.
    bool inString = false;
    bool escaped = false;
    bool afterString = false;
    bool afterColon = false;
    std::string lastString;

    // Inside it: the last elements, in a ring that keeps its strings' memory from one to the next.
    bool inArray = false;
    int depth = 0;
    std::vector<std::string> elements;
    size_t count = 0;
    size_t next = 0;
    std::string element;

    // The array's end: the kept readings are then passed on.
    bool passingKept = false;
    bool closeArray = false;
    size_t passed = 0;

    void putInArray(char c) {
        if (inString) {
            element += c;
            if (escaped) {
                escaped = false;
            } else if (c == '\\') {
                escaped = true;
            } else if (c == '"') {
                inString = false;
            }
            return;
        }
        if (depth == 0) {
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                return;
            }
            if (c == ',' || c == ']') {
                keep();
                if (c == ']') {
                    startPassingKept(true);
                }
                return;
            }
        }
        if (c == '"') {
            inString = true;
        } else if (c == '{' || c == '[') {
            depth++;
        } else if (c == '}' || c == ']') {
            depth--;
        }
        element += c;
    }

    void keep() {
        if (element.empty()) {
            return;
        }
        if (kept > 0) {
            elements[next] = element;
            next = (next + 1) % kept;
            if (count < kept) {
                count++;
            }
        }
        element.clear();
    }

    void startPassingKept(bool close) {
        inArray = false;
        passingKept = true;
        closeArray = close;
        passed = 0;
    }
};

#endif
