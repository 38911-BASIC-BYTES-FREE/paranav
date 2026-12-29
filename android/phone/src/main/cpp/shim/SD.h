#pragma once
// Phone build: the "SD card" is the app's files folder (always present)
class PhoneSD {
public:
    void end() {}
};
extern PhoneSD SD;
