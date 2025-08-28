#include <winsock2.h>
#include <ws2tcpip.h>
#include <iostream>
#include <thread>
#include <atomic>
#include <mutex>
#include <string>

#pragma comment(lib, "Ws2_32.lib")

int main() {
    WSADATA wsaData;
    SOCKET sock = INVALID_SOCKET;
    sockaddr_in srv{};
    std::atomic_bool running{ true };
    std::mutex io_mtx;

    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        std::cerr << "WSAStartup failed\n"; return 1;
    }

    sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock == INVALID_SOCKET) {
        std::cerr << "socket failed\n"; WSACleanup(); return 1;
    }

    srv.sin_family = AF_INET;
    srv.sin_port = htons(54000);
    inet_pton(AF_INET, "127.0.0.1", &srv.sin_addr);

    if (connect(sock, (sockaddr*)&srv, sizeof(srv)) == SOCKET_ERROR) {
        std::cerr << "connect failed\n"; closesocket(sock); WSACleanup(); return 1;
    }

    {
        std::lock_guard<std::mutex> lk(io_mtx);
        std::cout << "Connected to server. Type 'quit' to exit.\n";
    }

    // Поток приёма
    std::thread recvThread([&] {
        char buf[4096];
        while (running) {
            int n = recv(sock, buf, sizeof(buf) - 1, 0);
            if (n > 0) {
                buf[n] = '\0';
                std::lock_guard<std::mutex> lk(io_mtx);
                std::cout << "\nServer> " << buf << std::endl << "Client> " << std::flush;
                if (std::string(buf) == "quit") {
                    running = false;
                    shutdown(sock, SD_BOTH);
                    break;
                }
            }
            else {
                std::lock_guard<std::mutex> lk(io_mtx);
                std::cout << "\nServer disconnected.\n";
                running = false;
                break;
            }
        }
        });

    // Поток отправки
    std::thread sendThread([&] {
        std::string line;
        while (running) {
            {
                std::lock_guard<std::mutex> lk(io_mtx);
                std::cout << "Client> " << std::flush;
            }
            if (!std::getline(std::cin, line)) { running = false; break; }
            if (send(sock, line.c_str(), (int)line.size(), 0) == SOCKET_ERROR) {
                std::lock_guard<std::mutex> lk(io_mtx);
                std::cout << "send failed\n";
                running = false; break;
            }
            if (line == "quit") {
                running = false;
                shutdown(sock, SD_SEND);
                break;
            }
        }
        });

    sendThread.join();
    recvThread.join();

    closesocket(sock);
    WSACleanup();
    return 0;
}