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
    SOCKET listenSock = INVALID_SOCKET, clientSock = INVALID_SOCKET;
    sockaddr_in srv{}, cli{};
    int cliLen = sizeof(cli);
    std::atomic_bool running{ true };
    std::mutex io_mtx;

    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        std::cerr << "WSAStartup failed\n"; return 1;
    }

    listenSock = socket(AF_INET, SOCK_STREAM, 0);
    if (listenSock == INVALID_SOCKET) {
        std::cerr << "socket failed\n"; WSACleanup(); return 1;
    }

    srv.sin_family = AF_INET;
    srv.sin_addr.s_addr = INADDR_ANY;
    srv.sin_port = htons(54000);

    if (bind(listenSock, (sockaddr*)&srv, sizeof(srv)) == SOCKET_ERROR) {
        std::cerr << "bind failed\n"; closesocket(listenSock); WSACleanup(); return 1;
    }

    if (listen(listenSock, SOMAXCONN) == SOCKET_ERROR) {
        std::cerr << "listen failed\n"; closesocket(listenSock); WSACleanup(); return 1;
    }

    {
        std::lock_guard<std::mutex> lk(io_mtx);
        std::cout << "Server listening on 54000...\n";
    }

    clientSock = accept(listenSock, (sockaddr*)&cli, &cliLen);
    if (clientSock == INVALID_SOCKET) {
        std::cerr << "accept failed\n"; closesocket(listenSock); WSACleanup(); return 1;
    }

    {
        std::lock_guard<std::mutex> lk(io_mtx);
        std::cout << "Client connected.\n";
    }

    // Поток приёма
    std::thread recvThread([&] {
        char buf[4096];
        while (running) {
            int n = recv(clientSock, buf, sizeof(buf) - 1, 0);
            if (n > 0) {
                buf[n] = '\0';
                std::lock_guard<std::mutex> lk(io_mtx);
                std::cout << "\nClient> " << buf << std::endl << "Server> " << std::flush;
                if (std::string(buf) == "quit") {
                    running = false;
                    shutdown(clientSock, SD_BOTH);
                    break;
                }
            }
            else {
                std::lock_guard<std::mutex> lk(io_mtx);
                std::cout << "\nClient disconnected.\n";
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
                std::cout << "Server> " << std::flush;
            }
            if (!std::getline(std::cin, line)) { running = false; break; }
            if (send(clientSock, line.c_str(), (int)line.size(), 0) == SOCKET_ERROR) {
                std::lock_guard<std::mutex> lk(io_mtx);
                std::cout << "send failed\n";
                running = false; break;
            }
            if (line == "quit") {
                running = false;
                shutdown(clientSock, SD_SEND); // сообщаем, что больше не пишем
                break;
            }
        }
        });

    sendThread.join();
    recvThread.join();

    closesocket(clientSock);
    closesocket(listenSock);
    WSACleanup();
    return 0;
}