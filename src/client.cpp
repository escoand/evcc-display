#include "client.hpp"

#include <curl/curl.h>
#include <memory>
#include <stdexcept>

namespace evcc {
namespace {
constexpr std::size_t max_response = 4 * 1024 * 1024;
struct Response {
    std::string body;
    bool too_large = false;
    bool allocation_failed = false;
};

std::size_t receive(char* data, std::size_t size, std::size_t count, void* context) noexcept {
    auto& response = *static_cast<Response*>(context);
    if(size != 0 && count > (max_response - response.body.size()) / size) {
        response.too_large = true;
        return 0;
    }
    const auto bytes = size * count;
    try {
        response.body.append(data, bytes);
    } catch(const std::bad_alloc&) {
        response.allocation_failed = true;
        return 0;
    }
    return bytes;
}

struct CurlRuntime {
    CurlRuntime() {
        if(curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK)
            throw std::runtime_error("Unable to initialize libcurl");
    }
    ~CurlRuntime() { curl_global_cleanup(); }
};
}

Client::Client(const Options& options)
    : url_(options.url), key_(options.api_key), loadpoint_(options.loadpoint) {
    static const CurlRuntime runtime;
    (void)runtime;
}

std::string Client::request(const std::string& path, bool post) const {
    std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> handle(curl_easy_init(), curl_easy_cleanup);
    if(!handle) throw std::runtime_error("Unable to allocate HTTP client");
    const auto address = url_ + path;
    curl_slist* raw_headers = nullptr;
    if(!key_.empty()) {
        raw_headers = curl_slist_append(nullptr, ("Authorization: Bearer " + key_).c_str());
        if(!raw_headers) throw std::bad_alloc();
    }
    std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers(raw_headers, curl_slist_free_all);
    Response response;
    const auto set = [&](CURLoption option, auto value) {
        if(curl_easy_setopt(handle.get(), option, value) != CURLE_OK)
            throw std::runtime_error("Unable to configure HTTP client");
    };
    set(CURLOPT_URL, address.c_str());
    set(CURLOPT_HTTPHEADER, headers.get());
    set(CURLOPT_PROTOCOLS_STR, "http,https");
    set(CURLOPT_CONNECTTIMEOUT_MS, 1500L);
    set(CURLOPT_TIMEOUT_MS, 2500L);
    set(CURLOPT_NOSIGNAL, 1L);
    set(CURLOPT_WRITEFUNCTION, &receive);
    set(CURLOPT_WRITEDATA, &response);
    set(CURLOPT_USERAGENT, "evcc-display/0.1");
    // No redirects: never forward credentials or charging commands to another origin.
    set(CURLOPT_FOLLOWLOCATION, 0L);
    if(post) {
        set(CURLOPT_POST, 1L);
        set(CURLOPT_POSTFIELDS, "");
    }
    const auto result = curl_easy_perform(handle.get());
    if(response.too_large) throw std::runtime_error("evcc response exceeds 4 MiB");
    if(response.allocation_failed) throw std::runtime_error("Unable to allocate evcc response");
    if(result != CURLE_OK)
        throw std::runtime_error(std::string("evcc request failed: ") + curl_easy_strerror(result));
    long status = 0;
    if(curl_easy_getinfo(handle.get(), CURLINFO_RESPONSE_CODE, &status) != CURLE_OK)
        throw std::runtime_error("Unable to read evcc HTTP status");
    if(status < 200 || status >= 300)
        throw std::runtime_error("evcc HTTP " + std::to_string(status) + " at " + path);
    return response.body;
}

State Client::fetch() const {
    const auto body = request("/api/state", false);
    try {
        return parse_state(nlohmann::json::parse(body), loadpoint_);
    } catch(const nlohmann::json::exception&) {
        // JSON exception text can contain server content; keep credentials out of logs/UI.
        throw std::runtime_error("Invalid evcc state JSON or field type");
    }
}

void Client::set_mode(const State& state, Mode mode) const {
    for(const auto& path : mode_paths(state, loadpoint_, mode)) request(path, true);
}
}
