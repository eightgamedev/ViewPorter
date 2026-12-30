#pragma once

#include <cstddef>
#include <map>
#include <memory>
#include <string>

namespace viewport {

struct RemoteImage {
    std::size_t number = 0;
    bool hidden = false;
    std::string data;
    std::size_t generation = 0;
};

struct ImageSnapshot {
    std::map<std::string, RemoteImage> images;
    std::string status;
};

class ImageClient {
public:
    ImageClient(const std::string& host, const std::string& port);
    ~ImageClient();

    ImageClient(const ImageClient&) = delete;
    ImageClient& operator=(const ImageClient&) = delete;

    ImageSnapshot takeSnapshot();

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace viewport
