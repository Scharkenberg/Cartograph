// What this device has and what it lacks, for the log: on WinDroid much of Windows is new, and a gap there looks like a fault of the app.
#pragma once
#include <functional>

// Once in each run, when the user opens the log, as some of it wakes services. Nothing asks the user, and nothing tells where the device is.
// Call it on the user interface's thread; "done" comes on another one.
void CheckDevice(std::function<void()> done);
