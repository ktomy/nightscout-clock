#ifndef APP_H
#define APP_H

// The clock itself. A platform's entry point calls setup() once and then loop() forever, after
// preparing only what the functions in src/platform/ need to work.
namespace App {
void setup();
void loop();
}  // namespace App

#endif
