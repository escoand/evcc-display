#pragma once

#include "model.hpp"
#include "options.hpp"

namespace evcc {
class Client {
public:
    explicit Client(const Options& options);
    State fetch() const;
    void set_mode(const State& state, Mode mode) const;
private:
    std::string request(const std::string& path, bool post) const;
    std::string url_;
    std::string key_;
    int loadpoint_;
};
}
