#pragma once
#include <map>
#include <string>
// Phone build: NVS replaced by a small key=value file in the app's files folder
class Preferences {
public:
    bool begin(const char* name, bool readOnly = false);
    void end();
    double getDouble(const char* key, double def = 0);
    size_t putDouble(const char* key, double v);
private:
    std::string path_;
    bool ro_ = true, dirty_ = false;
    std::map<std::string, std::string> kv_;
};
