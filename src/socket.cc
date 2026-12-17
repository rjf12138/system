#include "system.h"

#include <algorithm>
#include <string>

#ifdef __RJF_WINDOWS__
#include <windows.h>
#endif

namespace os {

namespace {
#ifdef __RJF_WINDOWS__
void ensure_winsock(void)
{
    // C++11 的局部静态初始化是线程安全的，避免依赖 std::once_flag
    static const bool initialized = []() {
        WSADATA wsa_data;
        int ret = ::WSAStartup(MAKEWORD(2, 2), &wsa_data);
        if (ret != 0) {
            LOG_GLOBAL_ERROR("WSAStartup failed: %d", ret);
            return false;
        }
        return true;
    }();
    (void)initialized;
}
#endif

int last_socket_error(void)
{
#ifdef __RJF_WINDOWS__
    return ::WSAGetLastError();
#else
    return errno;
#endif
}

std::string socket_error_text(int code)
{
#ifdef __RJF_WINDOWS__
    char buffer[256] = {0};
    DWORD len = ::FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                                 nullptr, static_cast<DWORD>(code), 0,
                                 buffer, sizeof(buffer) - 1, nullptr);
    if (len > 0) {
        while (len > 0 && (buffer[len - 1] == '\r' || buffer[len - 1] == '\n')) {
            buffer[--len] = '\0';
        }
        return std::string(buffer, len);
    }
    return std::to_string(code);
#else
    return strerror(code);
#endif
}

bool socket_interrupted(int code)
{
#ifdef __RJF_WINDOWS__
    return code == WSAEINTR;
#else
    return code == EINTR;
#endif
}

bool socket_would_block(int code)
{
#ifdef __RJF_WINDOWS__
    return code == WSAEWOULDBLOCK || code == WSAEINPROGRESS;
#else
    return code == EAGAIN || code == EWOULDBLOCK;
#endif
}

bool socket_invalid(socket_handle_t handle)
{
#ifdef __RJF_WINDOWS__
    return handle == static_cast<socket_handle_t>(INVALID_SOCKET);
#else
    return handle < 0;
#endif
}

#ifdef __RJF_WINDOWS__
typedef SOCKET native_socket_t;
#else
typedef int native_socket_t;
#endif

native_socket_t native_socket(socket_handle_t handle)
{
    return static_cast<native_socket_t>(handle);
}

int close_native_socket(socket_handle_t handle)
{
#ifdef __RJF_WINDOWS__
    return ::closesocket(native_socket(handle));
#else
    return ::close(native_socket(handle));
#endif
}
} // namespace

SocketTCP::SocketTCP(void)
: is_enable_(false),
nonblocking_(false),
socket_(static_cast<socket_handle_t>(-1)),
port_(0)
{
#ifdef __RJF_WINDOWS__
    ensure_winsock();
#endif
}

SocketTCP::SocketTCP(std::string ip, uint16_t port)
: is_enable_(false),
nonblocking_(false),
socket_(static_cast<socket_handle_t>(-1)),
port_(0)
{
#ifdef __RJF_WINDOWS__
    ensure_winsock();
#endif
    this->create_socket(ip, port);
}

SocketTCP::~SocketTCP()
{
    this->close();
}

int 
SocketTCP::close(void)
{
    if (is_enable_ == false) {
        return 0;
    }

    socket_handle_t fd = socket_;
    socket_ = static_cast<socket_handle_t>(-1);
    is_enable_ = false;
    nonblocking_ = false;
    if (close_native_socket(fd) < 0) {
        LOG_ERROR("close failed: %s", socket_error_text(last_socket_error()).c_str());
        return -1;
    }

    return 0;
}

int 
SocketTCP::shutdown(int how)
{
    if (is_enable_ == false) {
        return 0;
    }

    if (::shutdown(native_socket(socket_), how) < 0) {
        LOG_ERROR("shutdown failed: %s", socket_error_text(last_socket_error()).c_str());
        return -1;
    }

    return 0;
}

int 
SocketTCP::setnonblocking(void)
{
    if (is_enable_ == false) {
        LOG_WARN("Please create socket first.");
        return -1;
    }
    
#ifdef __RJF_WINDOWS__
    u_long mode = 1;
    if (::ioctlsocket(native_socket(socket_), FIONBIO, &mode) != 0) {
        LOG_ERROR("ioctlsocket(FIONBIO): %s", socket_error_text(last_socket_error()).c_str());
        return -1;
    }
#else
    int old_option = ::fcntl(native_socket(socket_), F_GETFL);
    if (old_option < 0) {
        LOG_ERROR("fcntl(F_GETFL): %s", strerror(errno));
        return -1;
    }
    int new_option = old_option | O_NONBLOCK;
    int ret = ::fcntl(native_socket(socket_), F_SETFL, new_option);
    if (ret < 0) {
        LOG_ERROR("fcntl: %s", strerror(errno));
        return -1;
    }
#endif

    nonblocking_ = true;
    return 0;
}

int 
SocketTCP::set_reuse_addr(void)
{
    if (is_enable_ == false) {
        LOG_WARN("Please create socket first.");
        return -1;
    }

    int enable = 1;
    int ret = ::setsockopt(native_socket(socket_),SOL_SOCKET,SO_REUSEADDR,
                           reinterpret_cast<const char*>(&enable), sizeof(int));
    if (ret < 0) {
        LOG_ERROR("setsockopt: %s", socket_error_text(last_socket_error()).c_str());
        return -1;
    }

    return 0;
}

socket_handle_t
SocketTCP::get_socket(void)
{
    if (is_enable_ == false) {
        LOG_WARN("Please create socket first.");
        return static_cast<socket_handle_t>(-1);
    }
    
    return socket_;
}

int
SocketTCP::get_ip_info(std::string &ip, uint16_t &port)
{
    if (is_enable_ == false) {
        LOG_WARN("Please create socket first.");
        return -1;
    }

    ip = ip_;
    port = port_;

    return 0;
}

std::string 
SocketTCP::get_ip_info(void)
{
    if (is_enable_ == false) {
        return "";
    }
    return ip_ + ":" + std::to_string(port_);
}

bool 
SocketTCP::get_socket_state(void) const
{
    return is_enable_;
}

bool 
SocketTCP::check_ip_addr(std::string addr)
{
    int a,b,c,d;
    if ((sscanf(addr.c_str(), "%d.%d.%d.%d",&a,&b,&c,&d) == 4)
            && (a >= 0 && a <= 255)
            && (b >= 0 && b <= 255)
            && (c >= 0 && c <= 255)
            && (d >= 0 && d <= 255))
    {
        return true;
    }
    return false;
}

int
SocketTCP::get_addr_by_hostname(std::string hostname, std::string &addr)
{
    addr.clear();

    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;

    struct addrinfo *ailist = nullptr;
    int ret = ::getaddrinfo(hostname.c_str(), nullptr, &hints, &ailist);
    if (ret != 0) {
        LOG_WARN("getaddrinfo[%s]: %s", hostname.c_str(), gai_strerror(ret));
        return -1;
    }

    int result = -1;
    for (struct addrinfo *aip = ailist; aip != nullptr; aip = aip->ai_next) {
        if (aip->ai_family != AF_INET || aip->ai_addr == nullptr) {
            continue;
        }

        char abuf[INET_ADDRSTRLEN] = {0};
        const char *ip = ::inet_ntop(AF_INET, &reinterpret_cast<struct sockaddr_in*>(aip->ai_addr)->sin_addr,
                                     abuf, sizeof(abuf));
        if (ip == nullptr) {
            LOG_ERROR("inet_ntop: %s", socket_error_text(last_socket_error()).c_str());
            continue;
        }
        addr = ip;
        result = 0;
        break;
    }

    ::freeaddrinfo(ailist);
    if (result != 0) {
        LOG_WARN("Cant get IPv4 addr by hostname[%s]", hostname.c_str());
    }
    return result;
}

int 
SocketTCP::set_socket(socket_handle_t clisock, struct sockaddr_in *cliaddr, socklen_t *addrlen)
{
    if (is_enable_ == true) {
        LOG_WARN("set_socket failed, there's already opened a socket.");
        return -1;
    }
    if (socket_invalid(clisock) || cliaddr == nullptr || addrlen == nullptr) {
        return -1;
    }

    char buf[INET_ADDRSTRLEN] = {0};
    const char *ret = ::inet_ntop(AF_INET, &cliaddr->sin_addr, buf, sizeof(buf));
    if (ret == nullptr) {
        LOG_ERROR("inet_ntop: %s", socket_error_text(last_socket_error()).c_str());
        return -1;
    }

    ip_ = ret;
    port_ = ::ntohs(cliaddr->sin_port);
    addr_ = *cliaddr;
    socket_ = clisock;
    nonblocking_ = false;
    is_enable_ = true;

    return 0;
}

int 
SocketTCP::create_socket(std::string ip, uint16_t port)
{
    if (is_enable_ == true) {
        LOG_WARN("create_socket failed, there's already opened a socket.");
        return -1;
    }

    if (check_ip_addr(ip) == false) {
        std::string addr;
        int ret = get_addr_by_hostname(ip, addr);
        if (ret < 0 || addr.empty()) {
            return -1;
        }
        ip = addr;
    }

    ip_ = ip;
    port_ = port;
    memset(&addr_, 0, sizeof(struct sockaddr_in));

    int ret = ::inet_pton(AF_INET, ip_.c_str(), &addr_.sin_addr);
    if (ret  == 0) {
        LOG_WARN("Incorrect format of IP address: %s", ip_.c_str());
        return -1;
    } else if (ret < 0) {
        LOG_ERROR("inet_pton: %s", socket_error_text(last_socket_error()).c_str());
        return -1;
    }

    
    addr_.sin_family = AF_INET;
    addr_.sin_port = ::htons(port_);

    // 创建套接字
    socket_ = static_cast<socket_handle_t>(::socket(AF_INET, SOCK_STREAM, 0));
    if (socket_invalid(socket_)) {
        LOG_ERROR("socket: %s", socket_error_text(last_socket_error()).c_str());
        return -1;
    }

    nonblocking_ = false;
    is_enable_ = true;

    return 0;
}

// 这里listen()合并了 bind()和listen
int 
SocketTCP::listen(void)
{
    if (is_enable_ == false) {
        LOG_WARN("Please create socket first.");
        return -1;
    }

    int ret = ::bind(native_socket(socket_), reinterpret_cast<sockaddr*>(&addr_), sizeof(addr_));
    if (ret < 0) {
        LOG_ERROR("bind: %s", socket_error_text(last_socket_error()).c_str());
        this->close();
        return -1;
    }

    ret = ::listen(native_socket(socket_), SOMAXCONN);
    if (ret < 0) {
        LOG_ERROR("listen: %s", socket_error_text(last_socket_error()).c_str());
        this->close();
        return -1;
    }

    return 0;
}

int SocketTCP::connect(void)
{
    if (is_enable_ == false) {
        LOG_WARN("Please create socket first.");
        return -1;
    }

    int ret = ::connect(native_socket(socket_), reinterpret_cast<sockaddr*>(&addr_), sizeof(addr_));
    if (ret < 0) {
        LOG_ERROR("connect: %s. socket: %lld", socket_error_text(last_socket_error()).c_str(),
                  static_cast<long long>(socket_));
        this->close();
        return -1;
    }

    return 0;
}

int SocketTCP::accept(socket_handle_t &clisock, struct sockaddr *cliaddr, socklen_t *addrlen)
{
    if (is_enable_ == false) {
        LOG_WARN("Please create socket first.");
        return -1;
    }

    socket_handle_t ret = static_cast<socket_handle_t>(-1);
    int err = 0;
    do {
        ret = static_cast<socket_handle_t>(::accept(native_socket(socket_), cliaddr, addrlen));
        err = last_socket_error();
    } while (socket_invalid(ret) && socket_interrupted(err));

    if (socket_invalid(ret)) {
        // 监听 socket 不应因为一次临时错误被关闭，交给调用方决定是否退出
        if (socket_would_block(err)) {
            LOG_WARN("accept would block");
        } else {
            LOG_ERROR("accept: %s", socket_error_text(err).c_str());
        }
        return -1;
    }
    clisock = ret;

    return 0;
}

ssize_t 
SocketTCP::recv(ByteBuffer &buff, int flags)
{
    if (is_enable_ == false) {
        LOG_WARN("Please create socket first.");
        return -1;
    }

    bool nonblocking = nonblocking_;

    const int buffer_size = 2048;
    char buffer[buffer_size] = {0};
    ssize_t recv_size = 0;
    while (true) {
        ssize_t ret = static_cast<ssize_t>(::recv(native_socket(socket_), buffer, sizeof(buffer), flags));
        if (ret < 0) {
            int err = last_socket_error();
            if (socket_interrupted(err)) {
                continue;
            }
            if (socket_would_block(err)) {
                // 非阻塞 socket 已经读到没有数据：立即返回，交给 reactor 等待下一次
                // EPOLLIN 事件。绝对不能在这里 poll 等待，否则会阻塞整个事件线程。
                break;
            }
            LOG_ERROR("recv: %s", socket_error_text(err).c_str());
            this->close();
            break;
        }
        if (ret == 0) {
            break; // 对端关闭
        }

        ssize_t written = buff.write_bytes(buffer, static_cast<size_t>(ret));
        recv_size += ret;
        if (written != ret) {
            LOG_ERROR("ByteBuffer is full, close connection.");
            this->close();
            break;
        }

        // 阻塞 socket 一次 recv 后返回，避免在调用方未预期时一直等待
        if (nonblocking == false) {
            break;
        }
    }

    return recv_size;
}

ssize_t 
SocketTCP::send(ByteBuffer &buff, int flags)
{
    if (is_enable_ == false) {
        LOG_WARN("Please create socket first.");
        return -1;
    }

    if (buff.data_size() <= 0) {
        return 0;
    }

    int send_flags = flags;
#ifdef MSG_NOSIGNAL
    send_flags |= MSG_NOSIGNAL;
#endif

    ssize_t send_size = 0;
    while (buff.data_size() > 0) {
        size_t chunk = static_cast<size_t>(buff.get_cont_read_size());
        if (chunk == 0) {
            break;
        }

        ssize_t ret = static_cast<ssize_t>(::send(native_socket(socket_), buff.get_read_buffer_ptr(), chunk, send_flags));
        if (ret < 0) {
            int err = last_socket_error();
            if (socket_interrupted(err)) {
                continue;
            }
            if (socket_would_block(err)) {
                // 内核发送缓冲区已满：立即返回已经发送的字节数，剩余数据由调用方
                // 通过 EPOLLOUT 事件继续发送。不能 poll 等待，否则阻塞事件线程。
                break;
            }
            LOG_ERROR("send: %s", socket_error_text(err).c_str());
            break;
        }
        if (ret == 0) {
            break;
        }

        send_size += ret;
        buff.update_read_pos(ret);
    }

    return send_size;
}

//////////////////////////// Debug code ///////////////////////////////////////////////////
void 
SocketTCP::print_family(struct addrinfo *aip)
{
    printf(" family ");
    switch (aip->ai_family) {
        case AF_INET:
            printf("inet"); break;
        case AF_INET6:
            printf("inet6"); break;
        case AF_UNIX:
            printf("unix"); break;
        case AF_UNSPEC:
            printf("unspecified"); break;
        default:
            printf("unknown");
    }
}
void 
SocketTCP::print_type(struct addrinfo *aip)
{
    printf(" type ");
    switch (aip->ai_socktype) {
        case SOCK_STREAM:
            printf("stream"); break;
        case SOCK_DGRAM:
            printf("datagram"); break;
        case SOCK_SEQPACKET:
            printf("seqpacket"); break;
        case SOCK_RAW:
            printf("raw"); break;
        default:
            printf("unknown (%d)", aip->ai_socktype);
    }
}
void 
SocketTCP::print_protocol(struct addrinfo *aip)
{
    printf(" protocol ");
    switch (aip->ai_protocol) {
        case 0:
            printf("default"); break;
        case IPPROTO_TCP:
            printf("TCP"); break;
        case IPPROTO_UDP:
            printf("UDP"); break;
        case IPPROTO_RAW:
            printf("raw"); break;
        default:
            printf("unknown (%d)", aip->ai_protocol);
    }
}

void 
SocketTCP::print_flags(struct addrinfo *aip)
{
    printf(" flags ");
    if (aip->ai_flags == 0) {
        printf(" 0");
    } else {
        if (aip->ai_flags & AI_PASSIVE)  {
            printf(" passive");
        } 
        if (aip->ai_flags & AI_CANONNAME) {
            printf(" canon");
        } 
        if (aip->ai_flags & AI_NUMERICHOST) {
            printf(" numhost");
        }
        if (aip->ai_flags & AI_NUMERICSERV) {
            printf(" numserv");
        }
        if (aip->ai_flags & AI_V4MAPPED) {
            printf(" v4mapped");
        }
        if (aip->ai_flags &AI_ALL) {
            printf(" all");
        }
    }
}

void 
SocketTCP::test_getaddr(std::string str)
{
    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_flags = AI_CANONNAME;
    hints.ai_family = AF_UNSPEC;

    struct addrinfo *ailist = nullptr;
    int err = ::getaddrinfo(str.c_str(), nullptr, &hints, &ailist);
    if (err != 0) {
        printf("getaddrinfo: %s\n", gai_strerror(err));
        return;
    }

    for (struct addrinfo *aip = ailist; aip != nullptr; aip = aip->ai_next) {
        print_flags(aip);
        print_family(aip);
        print_type(aip);
        print_protocol(aip);
        printf("\n\thost %s", aip->ai_canonname ? aip->ai_canonname : "-");
        if (aip->ai_family == AF_INET && aip->ai_addr != nullptr) {
            struct sockaddr_in *sinp = reinterpret_cast<struct sockaddr_in*>(aip->ai_addr);
            char abuf[INET_ADDRSTRLEN] = {0};
            const char *addr = ::inet_ntop(AF_INET, &sinp->sin_addr, abuf, sizeof(abuf));
            printf(" address %s", addr ? addr : "unknown");
            printf(" port %d", ntohs(sinp->sin_port));
        }
        printf("\n");
    }

    ::freeaddrinfo(ailist);
}

}