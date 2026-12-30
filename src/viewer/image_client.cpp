#include "image_client.h"

#include <utility>

#include <boost/asio.hpp>
#include <boost/beast.hpp>
#include <nlohmann/json.hpp>

#include <mutex>
#include <thread>

namespace viewport {

class ImageClient::Impl {
public:
    Impl(std::string host, std::string port)
        : resolver_(context_), socket_(context_), host_(std::move(host)), port_(std::move(port)) {
        state_.status = "接続中...";
        resolver_.async_resolve(
                host_, port_,
                [this](boost::beast::error_code ec, boost::asio::ip::tcp::resolver::results_type results) {
                    if (ec) return fail("名前解決に失敗", ec);
                    connect(results);
                });
        thread_ = std::thread([this] { context_.run(); });
    }

    ~Impl() {
        context_.stop();
        if (thread_.joinable()) thread_.join();
    }

    ImageSnapshot takeSnapshot() {
        std::lock_guard lock(mutex_);
        ImageSnapshot result = state_;
        for (auto& [name, image] : state_.images) image.data.clear();
        return result;
    }

private:
    void connect(const boost::asio::ip::tcp::resolver::results_type& results) {
        boost::beast::get_lowest_layer(socket_).expires_after(std::chrono::seconds(5));
        boost::beast::get_lowest_layer(socket_).async_connect(
                results, [this](boost::beast::error_code error, const boost::asio::ip::tcp::endpoint&) {
                    if (error) return fail("接続に失敗", error);
                    handshake();
                });
    }

    void handshake() {
        boost::beast::get_lowest_layer(socket_).expires_never();
        socket_.set_option(boost::beast::websocket::stream_base::timeout::suggested(boost::beast::role_type::client));
        socket_.read_message_max(16 * 1024 * 1024);
        socket_.async_handshake(host_ + ":" + port_, "/", [this](boost::beast::error_code error) {
            if (error) return fail("WebSocket接続に失敗", error);
            setStatus("接続済み");
            read();
        });
    }

    void setStatus(std::string status) {
        std::lock_guard lock(mutex_);
        state_.status = std::move(status);
    }

    void fail(const char* operation, boost::beast::error_code error) {
        std::lock_guard lock(mutex_);
        state_.images.clear();
        state_.status = std::string(operation) + ": " + error.message();
    }

    void read() {
        socket_.async_read(buffer_, [this](boost::beast::error_code error, std::size_t) {
            if (error) return fail("切断されました", error);
            try {
                const auto message = nlohmann::json::parse(boost::beast::buffers_to_string(buffer_.data()));
                const std::string command = message.at("command").get<std::string>();
                std::lock_guard lock(mutex_);
                if (command == "createContainer") {
                    auto [it, inserted] = state_.images.try_emplace(message.at("container_name").get<std::string>());
                    auto& image = it->second;
                    if (inserted) image.generation = ++generation_;
                    image.number = message.at("container_number").get<std::size_t>();
                    image.hidden = message.at("hidden").get<bool>();
                } else if (command == "imshow") {
                    auto [it, inserted] = state_.images.try_emplace(message.at("container_name").get<std::string>());
                    auto& image = it->second;
                    if (inserted) image.generation = ++generation_;
                    image.data = message.at("image_data").get<std::string>();
                } else if (command == "destroyContainer") {
                    state_.images.erase(message.at("container_name").get<std::string>());
                }
            } catch (const nlohmann::json::exception& error) {
                setStatus(std::string("サーバーのメッセージが不正です: ") + error.what());
            }
            buffer_.consume(buffer_.size());
            read();
        });
    }

    boost::asio::io_context context_;
    boost::asio::ip::tcp::resolver resolver_;
    boost::beast::websocket::stream<boost::beast::tcp_stream> socket_;
    boost::beast::flat_buffer buffer_;
    std::string host_;
    std::string port_;
    std::mutex mutex_;
    ImageSnapshot state_;
    std::size_t generation_ = 0;
    std::thread thread_;
};

ImageClient::ImageClient(const std::string& host, const std::string& port)
    : impl_(std::make_unique<Impl>(host, port)) {}
ImageClient::~ImageClient() = default;
ImageSnapshot ImageClient::takeSnapshot() { return impl_->takeSnapshot(); }

}  // namespace viewport
