#include "image_client.h"

#include <utility>

#include <boost/asio.hpp>
#include <boost/beast.hpp>
#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <string>
#include <thread>

namespace viewport_test {

template <class Predicate>
bool waitFor(Predicate predicate) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (std::chrono::steady_clock::now() < deadline) {
        if (predicate()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

TEST(ImageClient, ReceivesUpdatesAndClearsImagesOnDisconnect) {
    boost::asio::io_context context;
    boost::asio::ip::tcp::acceptor acceptor{context, {boost::asio::ip::address_v4::loopback(), 0}};
    const auto port = acceptor.local_endpoint().port();
    std::atomic<int> stage{0};
    std::thread server([&] {
        boost::asio::ip::tcp::socket socket{context};
        acceptor.accept(socket);
        boost::beast::websocket::stream<boost::asio::ip::tcp::socket> stream{std::move(socket)};
        stream.accept();
        stream.write(boost::asio::buffer(std::string{R"({"command":"createContainer","container_name":"camera","container_number":2,"hidden":false})"}));
        stream.write(boost::asio::buffer(std::string{R"({"command":"imshow","container_name":"camera","image_data":"data:image/png;base64,AAAA"})"}));
        while (stage.load() < 1) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        stream.write(boost::asio::buffer(std::string{R"({"command":"createContainer","container_name":"camera","container_number":2,"hidden":true})"}));
        stream.write(boost::asio::buffer(std::string{R"({"command":"imshow","container_name":"camera","image_data":"data:image/jpg;base64,BBBB"})"}));
        while (stage.load() < 2) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        stream.write(boost::asio::buffer(std::string{R"({"command":"destroyContainer","container_name":"camera"})"}));
        stage.store(3);
        while (stage.load() < 4) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        stream.write(boost::asio::buffer(std::string{R"({"command":"createContainer","container_name":"camera","container_number":0,"hidden":false})"}));
        stream.write(boost::asio::buffer(std::string{R"({"command":"imshow","container_name":"camera","image_data":"data:image/jpg;base64,CCCC"})"}));
        stage.store(5);
        while (stage.load() < 6) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        boost::system::error_code ignored;
        stream.next_layer().close(ignored);
    });

    {
        viewport::ImageClient client{"127.0.0.1", std::to_string(port)};
        viewport::ImageSnapshot snapshot;
        EXPECT_TRUE(waitFor([&] {
            snapshot = client.takeSnapshot();
            return snapshot.images.contains("camera") && !snapshot.images.at("camera").data.empty();
        }));
        if (snapshot.images.contains("camera")) {
            EXPECT_EQ(snapshot.images.at("camera").data, "data:image/png;base64,AAAA");
            EXPECT_EQ(snapshot.images.at("camera").number, 2u);
            EXPECT_FALSE(snapshot.images.at("camera").hidden);
        }
        const auto firstGeneration = snapshot.images.contains("camera") ? snapshot.images.at("camera").generation : 0;
        const auto consumed = client.takeSnapshot();
        EXPECT_TRUE(consumed.images.contains("camera"));
        if (consumed.images.contains("camera")) EXPECT_TRUE(consumed.images.at("camera").data.empty());
        stage.store(1);
        EXPECT_TRUE(waitFor([&] {
            snapshot = client.takeSnapshot();
            return snapshot.images.contains("camera") &&
                   snapshot.images.at("camera").data == "data:image/jpg;base64,BBBB";
        }));
        if (snapshot.images.contains("camera")) EXPECT_TRUE(snapshot.images.at("camera").hidden);
        stage.store(2);
        EXPECT_TRUE(waitFor([&] {
            snapshot = client.takeSnapshot();
            return stage.load() >= 3 && snapshot.images.empty();
        }));
        stage.store(4);
        EXPECT_TRUE(waitFor([&] {
            snapshot = client.takeSnapshot();
            return snapshot.images.contains("camera") && snapshot.images.at("camera").data == "data:image/jpg;base64,CCCC";
        }));
        if (snapshot.images.contains("camera")) EXPECT_NE(snapshot.images.at("camera").generation, firstGeneration);
        stage.store(6);
        EXPECT_TRUE(waitFor([&] { return client.takeSnapshot().status.starts_with("切断されました:"); }));
        EXPECT_TRUE(client.takeSnapshot().images.empty());
    }
    stage.store(6);
    server.join();
}
}  // namespace viewport_test
