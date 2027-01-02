//
//  HTTPRequest
//

#ifndef HTTPREQUEST_HPP
#define HTTPREQUEST_HPP

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <array>
#include <chrono>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

#if defined(_WIN32) || defined(__CYGWIN__)
#  pragma push_macro("WIN32_LEAN_AND_MEAN")
#  pragma push_macro("NOMINMAX")
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif // WIN32_LEAN_AND_MEAN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif // NOMINMAX
#  include <winsock2.h>
#  if _WIN32_WINNT < _WIN32_WINNT_WINXP
extern "C" char *_strdup(const char *strSource);
#    define strdup _strdup
#    include <wspiapi.h>
#  endif // _WIN32_WINNT < _WIN32_WINNT_WINXP
#  include <ws2tcpip.h>
#  pragma pop_macro("WIN32_LEAN_AND_MEAN")
#  pragma pop_macro("NOMINMAX")
#else
#  include <errno.h>
#  include <fcntl.h>
#  include <netinet/in.h>
#  include <netdb.h>
#  include <poll.h>
#  include <sys/socket.h>
#  include <sys/types.h>
#  include <unistd.h>
#endif // defined(_WIN32) || defined(__CYGWIN__)

namespace http
{
    class RequestError final: public std::logic_error
    {
    public:
        using logic_error::logic_error;
        using logic_error::operator=;
    };

    class ResponseError final: public std::runtime_error
    {
    public:
        using runtime_error::runtime_error;
        using runtime_error::operator=;
    };

    enum class InternetProtocol: std::uint8_t
    {
        v4,
        v6
    };

    struct Uri final
    {
        std::string scheme;
        std::string user;
        std::string password;
        std::string host;
        std::string port;
        std::string path;
        std::string query;
        std::string fragment;
        bool hasQuery = false;
        bool hasUserInfo = false;
    };

    struct Version final
    {
        uint16_t major;
        uint16_t minor;
    };

    struct Status final
    {
        // RFC 7231, 6. Response Status Codes
        enum Code: std::uint16_t
        {
            Continue = 100,
            SwitchingProtocol = 101,
            Processing = 102,
            EarlyHints = 103,

            Ok = 200,
            Created = 201,
            Accepted = 202,
            NonAuthoritativeInformation = 203,
            NoContent = 204,
            ResetContent = 205,
            PartialContent = 206,
            MultiStatus = 207,
            AlreadyReported = 208,
            ImUsed = 226,

            MultipleChoice = 300,
            MovedPermanently = 301,
            Found = 302,
            SeeOther = 303,
            NotModified = 304,
            UseProxy = 305,
            TemporaryRedirect = 307,
            PermanentRedirect = 308,

            BadRequest = 400,
            Unauthorized = 401,
            PaymentRequired = 402,
            Forbidden = 403,
            NotFound = 404,
            MethodNotAllowed = 405,
            NotAcceptable = 406,
            ProxyAuthenticationRequired = 407,
            RequestTimeout = 408,
            Conflict = 409,
            Gone = 410,
            LengthRequired = 411,
            PreconditionFailed = 412,
            PayloadTooLarge = 413,
            UriTooLong = 414,
            UnsupportedMediaType = 415,
            RangeNotSatisfiable = 416,
            ExpectationFailed = 417,
            MisdirectedRequest = 421,
            UnprocessableEntity = 422,
            Locked = 423,
            FailedDependency = 424,
            TooEarly = 425,
            UpgradeRequired = 426,
            PreconditionRequired = 428,
            TooManyRequests = 429,
            RequestHeaderFieldsTooLarge = 431,
            UnavailableForLegalReasons = 451,

            InternalServerError = 500,
            NotImplemented = 501,
            BadGateway = 502,
            ServiceUnavailable = 503,
            GatewayTimeout = 504,
            HttpVersionNotSupported = 505,
            VariantAlsoNegotiates = 506,
            InsufficientStorage = 507,
            LoopDetected = 508,
            NotExtended = 510,
            NetworkAuthenticationRequired = 511
        };

        Version version;
        std::uint16_t code;
        std::string reason;
    };

    using HeaderField = std::pair<std::string, std::string>;
    using HeaderFields = std::vector<HeaderField>;

    struct ResponseLimits final
    {
        // A limit of zero disables the corresponding size check.
        // Total size of the informational and final response header sections.
        // Also limits the trailer section separately.
        std::size_t maxHeaderSize = 64U * 1024U;
        // Maximum number of bytes in the decoded response body.
        std::size_t maxBodySize = 64U * 1024U * 1024U;
        // Maximum size of a chunk-size line, including its terminating CRLF.
        std::size_t maxChunkSizeLineSize = 8U * 1024U;
    };

    struct Response final
    {
        Status status;
        HeaderFields headerFields;
        std::vector<std::uint8_t> body;
        HeaderFields trailerFields{};
    };

    inline namespace detail
    {
#if defined(_WIN32) || defined(__CYGWIN__)
        namespace winsock
        {
            class ErrorCategory final: public std::error_category
            {
            public:
                const char* name() const noexcept override
                {
                    return "Windows Sockets API";
                }

                std::string message(const int condition) const override
                {
                    switch (condition)
                    {
                        case WSA_INVALID_HANDLE: return "Specified event object handle is invalid";
                        case WSA_NOT_ENOUGH_MEMORY: return "Insufficient memory available";
                        case WSA_INVALID_PARAMETER: return "One or more parameters are invalid";
                        case WSA_OPERATION_ABORTED: return "Overlapped operation aborted";
                        case WSA_IO_INCOMPLETE: return "Overlapped I/O event object not in signaled state";
                        case WSA_IO_PENDING: return "Overlapped operations will complete later";
                        case WSAEINTR: return "Interrupted function call";
                        case WSAEBADF: return "File handle is not valid";
                        case WSAEACCES: return "Permission denied";
                        case WSAEFAULT: return "Bad address";
                        case WSAEINVAL: return "Invalid argument";
                        case WSAEMFILE: return "Too many open files";
                        case WSAEWOULDBLOCK: return "Resource temporarily unavailable";
                        case WSAEINPROGRESS: return "Operation now in progress";
                        case WSAEALREADY: return "Operation already in progress";
                        case WSAENOTSOCK: return "Socket operation on nonsocket";
                        case WSAEDESTADDRREQ: return "Destination address required";
                        case WSAEMSGSIZE: return "Message too long";
                        case WSAEPROTOTYPE: return "Protocol wrong type for socket";
                        case WSAENOPROTOOPT: return "Bad protocol option";
                        case WSAEPROTONOSUPPORT: return "Protocol not supported";
                        case WSAESOCKTNOSUPPORT: return "Socket type not supported";
                        case WSAEOPNOTSUPP: return "Operation not supported";
                        case WSAEPFNOSUPPORT: return "Protocol family not supported";
                        case WSAEAFNOSUPPORT: return "Address family not supported by protocol family";
                        case WSAEADDRINUSE: return "Address already in use";
                        case WSAEADDRNOTAVAIL: return "Cannot assign requested address";
                        case WSAENETDOWN: return "Network is down";
                        case WSAENETUNREACH: return "Network is unreachable";
                        case WSAENETRESET: return "Network dropped connection on reset";
                        case WSAECONNABORTED: return "Software caused connection abort";
                        case WSAECONNRESET: return "Connection reset by peer";
                        case WSAENOBUFS: return "No buffer space available";
                        case WSAEISCONN: return "Socket is already connected";
                        case WSAENOTCONN: return "Socket is not connected";
                        case WSAESHUTDOWN: return "Cannot send after socket shutdown";
                        case WSAETOOMANYREFS: return "Too many references";
                        case WSAETIMEDOUT: return "Connection timed out";
                        case WSAECONNREFUSED: return "Connection refused";
                        case WSAELOOP: return "Cannot translate name";
                        case WSAENAMETOOLONG: return "Name too long";
                        case WSAEHOSTDOWN: return "Host is down";
                        case WSAEHOSTUNREACH: return "No route to host";
                        case WSAENOTEMPTY: return "Directory not empty";
                        case WSAEPROCLIM: return "Too many processes";
                        case WSAEUSERS: return "User quota exceeded";
                        case WSAEDQUOT: return "Disk quota exceeded";
                        case WSAESTALE: return "Stale file handle reference";
                        case WSAEREMOTE: return "Item is remote";
                        case WSASYSNOTREADY: return "Network subsystem is unavailable";
                        case WSAVERNOTSUPPORTED: return "Winsock.dll version out of range";
                        case WSANOTINITIALISED: return "Successful WSAStartup not yet performed";
                        case WSAEDISCON: return "Graceful shutdown in progress";
                        case WSAENOMORE: return "No more results";
                        case WSAECANCELLED: return "Call has been canceled";
                        case WSAEINVALIDPROCTABLE: return "Procedure call table is invalid";
                        case WSAEINVALIDPROVIDER: return "Service provider is invalid";
                        case WSAEPROVIDERFAILEDINIT: return "Service provider failed to initialize";
                        case WSASYSCALLFAILURE: return "System call failure";
                        case WSASERVICE_NOT_FOUND: return "Service not found";
                        case WSATYPE_NOT_FOUND: return "Class type not found";
                        case WSA_E_NO_MORE: return "No more results";
                        case WSA_E_CANCELLED: return "Call was canceled";
                        case WSAEREFUSED: return "Database query was refused";
                        case WSAHOST_NOT_FOUND: return "Host not found";
                        case WSATRY_AGAIN: return "Nonauthoritative host not found";
                        case WSANO_RECOVERY: return "This is a nonrecoverable error";
                        case WSANO_DATA: return "Valid name, no data record of requested type";
                        case WSA_QOS_RECEIVERS: return "QoS receivers";
                        case WSA_QOS_SENDERS: return "QoS senders";
                        case WSA_QOS_NO_SENDERS: return "No QoS senders";
                        case WSA_QOS_NO_RECEIVERS: return "QoS no receivers";
                        case WSA_QOS_REQUEST_CONFIRMED: return "QoS request confirmed";
                        case WSA_QOS_ADMISSION_FAILURE: return "QoS admission error";
                        case WSA_QOS_POLICY_FAILURE: return "QoS policy failure";
                        case WSA_QOS_BAD_STYLE: return "QoS bad style";
                        case WSA_QOS_BAD_OBJECT: return "QoS bad object";
                        case WSA_QOS_TRAFFIC_CTRL_ERROR: return "QoS traffic control error";
                        case WSA_QOS_GENERIC_ERROR: return "QoS generic error";
                        case WSA_QOS_ESERVICETYPE: return "QoS service type error";
                        case WSA_QOS_EFLOWSPEC: return "QoS flowspec error";
                        case WSA_QOS_EPROVSPECBUF: return "Invalid QoS provider buffer";
                        case WSA_QOS_EFILTERSTYLE: return "Invalid QoS filter style";
                        case WSA_QOS_EFILTERTYPE: return "Invalid QoS filter type";
                        case WSA_QOS_EFILTERCOUNT: return "Incorrect QoS filter count";
                        case WSA_QOS_EOBJLENGTH: return "Invalid QoS object length";
                        case WSA_QOS_EFLOWCOUNT: return "Incorrect QoS flow count";
                        case WSA_QOS_EUNKOWNPSOBJ: return "Unrecognized QoS object";
                        case WSA_QOS_EPOLICYOBJ: return "Invalid QoS policy object";
                        case WSA_QOS_EFLOWDESC: return "Invalid QoS flow descriptor";
                        case WSA_QOS_EPSFLOWSPEC: return "Invalid QoS provider-specific flowspec";
                        case WSA_QOS_EPSFILTERSPEC: return "Invalid QoS provider-specific filterspec";
                        case WSA_QOS_ESDMODEOBJ: return "Invalid QoS shape discard mode object";
                        case WSA_QOS_ESHAPERATEOBJ: return "Invalid QoS shaping rate object";
                        case WSA_QOS_RESERVED_PETYPE: return "Reserved policy QoS element type";
                        default: return "Unknown error (" + std::to_string(condition) + ")";
                    }
                }
            };

            inline const ErrorCategory errorCategory;

            class Api final
            {
            public:
                Api()
                {
                    WSADATA wsaData;
                    const auto error = WSAStartup(MAKEWORD(2, 2), &wsaData);
                    if (error != 0)
                        throw std::system_error{error, errorCategory, "WSAStartup failed"};

                    if (LOBYTE(wsaData.wVersion) != 2 || HIBYTE(wsaData.wVersion) != 2)
                    {
                        WSACleanup();
                        throw std::runtime_error{"Invalid WinSock version"};
                    }

                    started = true;
                }

                ~Api()
                {
                    if (started) WSACleanup();
                }

                Api(Api&& other) noexcept:
                    started{std::exchange(other.started, false)}
                {
                }

                Api& operator=(Api&& other) noexcept
                {
                    if (&other == this) return *this;
                    if (started) WSACleanup();
                    started = std::exchange(other.started, false);
                    return *this;
                }

            private:
                bool started = false;
            };
        }
#endif // defined(_WIN32) || defined(__CYGWIN__)

        constexpr int getAddressFamily(const InternetProtocol internetProtocol)
        {
            return (internetProtocol == InternetProtocol::v4) ? AF_INET :
                (internetProtocol == InternetProtocol::v6) ? AF_INET6 :
                throw RequestError{"Unsupported protocol"};
        }

        class Socket final
        {
        public:
#if defined(_WIN32) || defined(__CYGWIN__)
            using Type = SOCKET;
            static constexpr Type invalid = INVALID_SOCKET;
#else
            using Type = int;
            static constexpr Type invalid = -1;
#endif // defined(_WIN32) || defined(__CYGWIN__)

            explicit Socket(const InternetProtocol internetProtocol):
                endpoint{socket(getAddressFamily(internetProtocol), SOCK_STREAM, IPPROTO_TCP)}
            {
                if (endpoint == invalid)
#if defined(_WIN32) || defined(__CYGWIN__)
                    throw std::system_error{WSAGetLastError(), winsock::errorCategory, "Failed to create socket"};
#else
                    throw std::system_error{errno, std::system_category(), "Failed to create socket"};
#endif // defined(_WIN32) || defined(__CYGWIN__)

#if defined(_WIN32) || defined(__CYGWIN__)
                ULONG mode = 1;
                if (ioctlsocket(endpoint, FIONBIO, &mode) == SOCKET_ERROR)
                {
                    close();
                    throw std::system_error{WSAGetLastError(), winsock::errorCategory, "Failed to get socket flags"};
                }
#else
                const auto flags = fcntl(endpoint, F_GETFL);
                if (flags == -1)
                {
                    close();
                    throw std::system_error{errno, std::system_category(), "Failed to get socket flags"};
                }

                if (fcntl(endpoint, F_SETFL, flags | O_NONBLOCK) == -1)
                {
                    close();
                    throw std::system_error{errno, std::system_category(), "Failed to set socket flags"};
                }
#endif // defined(_WIN32) || defined(__CYGWIN__)

#ifdef __APPLE__
                const int value = 1;
                if (setsockopt(endpoint, SOL_SOCKET, SO_NOSIGPIPE, &value, sizeof(value)) == -1)
                {
                    close();
                    throw std::system_error{errno, std::system_category(), "Failed to set socket option"};
                }
#endif // __APPLE__
            }

            ~Socket()
            {
                if (endpoint != invalid) close();
            }

            Socket(Socket&& other) noexcept:
                endpoint{std::exchange(other.endpoint, invalid)}
            {
            }

            Socket& operator=(Socket&& other) noexcept
            {
                if (&other == this) return *this;
                if (endpoint != invalid) close();
                endpoint = std::exchange(other.endpoint, invalid);
                return *this;
            }

            void connect(const struct sockaddr* address, const socklen_t addressSize, const std::int64_t timeout)
            {
#if defined(_WIN32) || defined(__CYGWIN__)
                auto result = ::connect(endpoint, address, addressSize);
                while (result == -1 && WSAGetLastError() == WSAEINTR)
                    result = ::connect(endpoint, address, addressSize);

                if (result == -1)
                {
                    if (WSAGetLastError() == WSAEWOULDBLOCK)
                    {
                        select(SelectType::connect, timeout);

                        char socketErrorPointer[sizeof(int)];
                        socklen_t optionLength = sizeof(socketErrorPointer);
                        if (getsockopt(endpoint, SOL_SOCKET, SO_ERROR, socketErrorPointer, &optionLength) == SOCKET_ERROR)
                            throw std::system_error{WSAGetLastError(), winsock::errorCategory, "Failed to get socket option"};

                        int socketError;
                        std::memcpy(&socketError, socketErrorPointer, sizeof(socketErrorPointer));

                        if (socketError != 0)
                            throw std::system_error{socketError, winsock::errorCategory, "Failed to connect"};
                    }
                    else
                        throw std::system_error{WSAGetLastError(), winsock::errorCategory, "Failed to connect"};
                }
#else
                auto result = ::connect(endpoint, address, addressSize);
                while (result == -1 && errno == EINTR)
                    result = ::connect(endpoint, address, addressSize);

                if (result == -1)
                {
                    if (errno == EINPROGRESS)
                    {
                        select(SelectType::connect, timeout);

                        int socketError;
                        socklen_t optionLength = sizeof(socketError);
                        if (getsockopt(endpoint, SOL_SOCKET, SO_ERROR, &socketError, &optionLength) == -1)
                            throw std::system_error{errno, std::system_category(), "Failed to get socket option"};

                        if (socketError != 0)
                            throw std::system_error{socketError, std::system_category(), "Failed to connect"};
                    }
                    else
                        throw std::system_error{errno, std::system_category(), "Failed to connect"};
                }
#endif // defined(_WIN32) || defined(__CYGWIN__)
            }

            std::size_t send(const void* buffer, const std::size_t length, const std::int64_t timeout)
            {
                select(SelectType::write, timeout);
#if defined(_WIN32) || defined(__CYGWIN__)
                auto result = ::send(endpoint, reinterpret_cast<const char*>(buffer),
                                     static_cast<int>(length), 0);

                while (result == SOCKET_ERROR && WSAGetLastError() == WSAEINTR)
                    result = ::send(endpoint, reinterpret_cast<const char*>(buffer),
                                    static_cast<int>(length), 0);

                if (result == SOCKET_ERROR)
                    throw std::system_error{WSAGetLastError(), winsock::errorCategory, "Failed to send data"};
#else
                auto result = ::send(endpoint, reinterpret_cast<const char*>(buffer),
                                     length, noSignal);

                while (result == -1 && errno == EINTR)
                    result = ::send(endpoint, reinterpret_cast<const char*>(buffer),
                                    length, noSignal);

                if (result == -1)
                    throw std::system_error{errno, std::system_category(), "Failed to send data"};
#endif // defined(_WIN32) || defined(__CYGWIN__)
                return static_cast<std::size_t>(result);
            }

            std::size_t recv(void* buffer, const std::size_t length, const std::int64_t timeout)
            {
                select(SelectType::read, timeout);
#if defined(_WIN32) || defined(__CYGWIN__)
                auto result = ::recv(endpoint, reinterpret_cast<char*>(buffer),
                                     static_cast<int>(length), 0);

                while (result == SOCKET_ERROR && WSAGetLastError() == WSAEINTR)
                    result = ::recv(endpoint, reinterpret_cast<char*>(buffer),
                                    static_cast<int>(length), 0);

                if (result == SOCKET_ERROR)
                    throw std::system_error{WSAGetLastError(), winsock::errorCategory, "Failed to read data"};
#else
                auto result = ::recv(endpoint, reinterpret_cast<char*>(buffer),
                                     length, noSignal);

                while (result == -1 && errno == EINTR)
                    result = ::recv(endpoint, reinterpret_cast<char*>(buffer),
                                    length, noSignal);

                if (result == -1)
                    throw std::system_error{errno, std::system_category(), "Failed to read data"};
#endif // defined(_WIN32) || defined(__CYGWIN__)
                return static_cast<std::size_t>(result);
            }

        private:
            enum class SelectType
            {
                read,
                write,
                connect
            };

            void select(const SelectType type, const std::int64_t timeout)
            {
#if defined(_WIN32) || defined(__CYGWIN__)
                TIMEVAL selectTimeout{
                    static_cast<LONG>(timeout / 1000),
                    static_cast<LONG>((timeout % 1000) * 1000)
                };
                int count;
                do
                {
                    fd_set descriptorSet;
                    FD_ZERO(&descriptorSet);
                    FD_SET(endpoint, &descriptorSet);

                    // Winsock reports failed nonblocking connections in exceptfds.
                    fd_set exceptionSet;
                    FD_ZERO(&exceptionSet);
                    FD_SET(endpoint, &exceptionSet);

                    count = ::select(0,
                                     (type == SelectType::read) ? &descriptorSet : nullptr,
                                     (type != SelectType::read) ? &descriptorSet : nullptr,
                                     (type == SelectType::connect) ? &exceptionSet : nullptr,
                                     (timeout >= 0) ? &selectTimeout : nullptr);
                }
                while (count == SOCKET_ERROR && WSAGetLastError() == WSAEINTR);

                if (count == SOCKET_ERROR)
                    throw std::system_error{WSAGetLastError(), winsock::errorCategory, "Failed to select socket"};
                else if (count == 0)
                    throw ResponseError{"Request timed out"};
#else
                if (endpoint == invalid)
                    throw std::system_error{EBADF, std::system_category(), "Invalid socket"};

                const auto startTime = std::chrono::steady_clock::now();
                auto remaining = timeout;
                const auto maxPollTimeout = static_cast<std::int64_t>((std::numeric_limits<int>::max)());
                const auto events = static_cast<short>((type == SelectType::read) ? POLLIN : POLLOUT);

                for (;;)
                {
                    pollfd descriptor{endpoint, events, 0};
                    const auto pollTimeout = (remaining < 0) ? -1 :
                        static_cast<int>((std::min)(remaining, maxPollTimeout));
                    const auto count = ::poll(&descriptor, 1, pollTimeout);

                    if (count > 0)
                    {
                        if (descriptor.revents & POLLNVAL)
                            throw std::system_error{EBADF, std::system_category(), "Invalid socket"};

                        // Let the socket operation handle POLLERR and POLLHUP.
                        // A hung-up socket may still have unread data.
                        return;
                    }

                    if (count == -1 && errno != EINTR)
                        throw std::system_error{errno, std::system_category(), "Failed to poll socket"};

                    if (timeout >= 0)
                    {
                        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::steady_clock::now() - startTime).count();
                        if (elapsed >= timeout)
                            throw ResponseError{"Request timed out"};
                        remaining = timeout - elapsed;
                    }
                }
#endif // defined(_WIN32) || defined(__CYGWIN__)
            }

            void close() noexcept
            {
#if defined(_WIN32) || defined(__CYGWIN__)
                closesocket(endpoint);
#else
                ::close(endpoint);
#endif // defined(_WIN32) || defined(__CYGWIN__)
            }

#if defined(__unix__) && !defined(__APPLE__) && !defined(__CYGWIN__)
            static constexpr int noSignal = MSG_NOSIGNAL;
#else
            static constexpr int noSignal = 0;
#endif // defined(__unix__) && !defined(__APPLE__)

            Type endpoint = invalid;
        };

        inline char toLower(const char c) noexcept
        {
            return (c >= 'A' && c <= 'Z') ? c - ('A' - 'a') : c;
        }

        template <class T>
        T toLower(const T& s)
        {
            T result = s;
            for (auto& c : result) c = toLower(c);
            return result;
        }

        // RFC 7230, 3.2.3. WhiteSpace
        template <typename C>
        constexpr bool isWhiteSpaceChar(const C c) noexcept
        {
            return c == 0x20 || c == 0x09; // space or tab
        };

        // RFC 5234, Appendix B.1. Core Rules
        template <typename C>
        constexpr bool isDigitChar(const C c) noexcept
        {
            return c >= 0x30 && c <= 0x39; // 0 - 9
        }

        // RFC 5234, Appendix B.1. Core Rules
        template <typename C>
        constexpr bool isAlphaChar(const C c) noexcept
        {
            return
                (c >= 0x61 && c <= 0x7A) || // a - z
                (c >= 0x41 && c <= 0x5A); // A - Z
        }

        // RFC 7230, 3.2.6. Field Value Components
        template <typename C>
        constexpr bool isTokenChar(const C c) noexcept
        {
            return c == 0x21 || // !
                c == 0x23 || // #
                c == 0x24 || // $
                c == 0x25 || // %
                c == 0x26 || // &
                c == 0x27 || // '
                c == 0x2A || // *
                c == 0x2B || // +
                c == 0x2D || // -
                c == 0x2E || // .
                c == 0x5E || // ^
                c == 0x5F || // _
                c == 0x60 || // `
                c == 0x7C || // |
                c == 0x7E || // ~
                isDigitChar(c) ||
                isAlphaChar(c);
        };

        // RFC 5234, Appendix B.1. Core Rules
        template <typename C>
        constexpr bool isVisibleChar(const C c) noexcept
        {
            return c >= 0x21 && c <= 0x7E;
        }

        // RFC 7230, Appendix B. Collected ABNF
        template <typename C>
        constexpr bool isObsoleteTextChar(const C c) noexcept
        {
            return static_cast<unsigned char>(c) >= 0x80 &&
                static_cast<unsigned char>(c) <= 0xFF;
        }

        template <class Iterator>
        Iterator skipWhiteSpaces(const Iterator begin, const Iterator end)
        {
            for (auto i = begin; i != end; ++i)
                if (!isWhiteSpaceChar(*i))
                    return i;

            return end;
        }

        // RFC 5234, Appendix B.1. Core Rules
        template <typename T, typename C, typename std::enable_if<std::is_unsigned<T>::value>::type* = nullptr>
        constexpr T digitToUint(const C c)
        {
            // DIGIT
            return (c >= 0x30 && c <= 0x39) ? static_cast<T>(c - 0x30) : // 0 - 9
                throw ResponseError{"Invalid digit"};
        }

        // RFC 5234, Appendix B.1. Core Rules
        template <typename T, typename C, typename std::enable_if<std::is_unsigned<T>::value>::type* = nullptr>
        constexpr T hexDigitToUint(const C c)
        {
            // HEXDIG
            return (c >= 0x30 && c <= 0x39) ? static_cast<T>(c - 0x30) : // 0 - 9
                (c >= 0x41 && c <= 0x46) ? static_cast<T>(c - 0x41) + T(10) : // A - Z
                (c >= 0x61 && c <= 0x66) ? static_cast<T>(c - 0x61) + T(10) : // a - z, some services send lower-case hex digits
                throw ResponseError{"Invalid hex digit"};
        }

        inline bool isValidUriComponent(const std::string& value, const std::string& additionalChars);

        // RFC 3986, 2.1. Percent-Encoding
        inline std::string decodeUriComponent(const std::string& value, const bool unreservedOnly = false)
        {
            static const std::string unreservedChars = "-._~";

            const auto isHexDigit = [](const char c) noexcept {
                return isDigitChar(c) || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f');
            };

            std::string result;
            result.reserve(value.size());
            for (std::size_t i = 0; i < value.size(); ++i)
            {
                auto c = value[i];
                if (c == '%')
                {
                    if (value.size() - i < 3 || !isHexDigit(value[i + 1]) || !isHexDigit(value[i + 2]))
                        throw RequestError{"Invalid URI percent encoding"};

                    c = static_cast<char>(hexDigitToUint<std::uint8_t>(value[i + 1]) * 16U +
                                          hexDigitToUint<std::uint8_t>(value[i + 2]));
                    i += 2;

                    if (unreservedOnly && !isAlphaChar(c) && !isDigitChar(c) &&
                        unreservedChars.find(c) == std::string::npos)
                        throw RequestError{"Unsupported percent-encoded host character"};
                }

                result.push_back(c);
            }

            return result;
        }

        // RFC 3986, 3.2.2. IPv4address
        inline bool isValidIpv4Address(const std::string& address)
        {
            unsigned int octets = 0;
            std::size_t begin = 0U;

            for (;;)
            {
                const auto separator = address.find('.', begin);
                const auto end = separator == std::string::npos ? address.size() : separator;
                const auto length = end - begin;
                if (length == 0 || length > 3 || (length > 1 && address[begin] == '0'))
                    return false;

                unsigned int octet = 0;
                for (auto i = begin; i != end; ++i)
                {
                    if (!isDigitChar(address[i]))
                        return false;

                    octet = octet * 10U + static_cast<unsigned int>(address[i] - '0');
                }

                if (octet > 255U || ++octets > 4U)
                    return false;

                if (separator == std::string::npos) return octets == 4U;
                begin = separator + 1;
            }
        }

        // RFC 3986, 3.2.2. IPv6address
        inline bool countIpv6Parts(const std::string& address, const bool allowIpv4, unsigned int& parts)
        {
            if (address.empty()) return true;

            std::size_t begin = 0U;
            for (;;)
            {
                const auto separator = address.find(':', begin);
                const auto end = separator == std::string::npos ? address.size() : separator;
                const auto length = end - begin;
                if (length == 0) return false;

                if (allowIpv4 && separator == std::string::npos && address.find('.', begin) != std::string::npos)
                {
                    if (!isValidIpv4Address(address.substr(begin)))
                        return false;

                    parts += 2U;
                }
                else
                {
                    if (length > 4 || !std::all_of(address.begin() + static_cast<std::ptrdiff_t>(begin),
                        address.begin() + static_cast<std::ptrdiff_t>(end), [](const char c) noexcept {
                            return isDigitChar(c) || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f');
                        }))
                        return false;

                    ++parts;
                }

                if (parts > 8U) return false;
                if (separator == std::string::npos) return true;
                begin = separator + 1;
            }
        }

        inline bool isValidIpv6Address(const std::string& address)
        {
            if (address.empty()) return false;

            unsigned int parts = 0;
            const auto compression = address.find("::");
            if (compression == std::string::npos)
                return countIpv6Parts(address, true, parts) && parts == 8U;

            if (address.find("::", compression + 2) != std::string::npos)
                return false;

            return countIpv6Parts(address.substr(0, compression), false, parts) &&
                countIpv6Parts(address.substr(compression + 2), true, parts) && parts < 8U;
        }

        inline std::string normalizeUriHost(const std::string& host)
        {
            if (host.empty())
                throw RequestError{"Invalid request host"};

            if (host.find(':') != std::string::npos)
            {
                if (!isValidIpv6Address(host))
                    throw RequestError{"Invalid IPv6 address"};

                return host;
            }

            if (!isValidUriComponent(host, ""))
                throw RequestError{"Invalid request host"};

            // RFC 3986, 6.2.2.2: unreserved octets can be decoded without changing URI semantics.
            return decodeUriComponent(host, true);
        }

        inline bool isValidUriPort(const std::string& port)
        {
            if (port.empty()) return true; // use the default port

            unsigned int value = 0U;
            for (const auto c : port)
            {
                if (!isDigitChar(c))
                    return false;

                const auto digit = static_cast<unsigned int>(c - '0');
                if (value > (65535U - digit) / 10U)
                    return false;

                value = value * 10U + digit;
            }

            return value != 0U;
        }

        // RFC 7617, 2. The 'Basic' Authentication Scheme
        inline bool isValidUriCredentials(const std::string& user, const std::string& password)
        {
            const auto isControl = [](const char c) noexcept {
                return static_cast<unsigned char>(c) < 0x20U || c == 0x7F;
            };

            return user.find(':') == std::string::npos &&
                std::none_of(user.begin(), user.end(), isControl) &&
                std::none_of(password.begin(), password.end(), isControl);
        }

        // RFC 3986, 3. Syntax Components
        template <class Iterator>
        Uri parseUri(const Iterator begin, const Iterator end)
        {
            Uri result;

            // RFC 3986, 3.1. Scheme
            auto i = begin;
            if (i == end || !isAlphaChar(*begin))
                throw RequestError{"Invalid scheme"};

            result.scheme.push_back(*i++);

            for (; i != end && (isAlphaChar(*i) || isDigitChar(*i) || *i == '+' || *i == '-' || *i == '.'); ++i)
                result.scheme.push_back(*i);

            result.scheme = toLower(result.scheme);
            if (i == end || *i++ != ':')
                throw RequestError{"Invalid scheme"};
            if (i == end || *i++ != '/')
                throw RequestError{"Invalid scheme"};
            if (i == end || *i++ != '/')
                throw RequestError{"Invalid scheme"};

            // RFC 3986, 3.2. Authority
            std::string authority = std::string(i, end);

            // RFC 3986, 3.5. Fragment
            const auto fragmentPosition = authority.find('#');
            if (fragmentPosition != std::string::npos)
            {
                result.fragment = authority.substr(fragmentPosition + 1);
                if (!isValidUriComponent(result.fragment, ":@/?"))
                    throw RequestError{"Invalid URI fragment"};

                authority.resize(fragmentPosition); // remove the fragment part
            }

            // RFC 3986, 3.4. Query
            const auto queryPosition = authority.find('?');
            if (queryPosition != std::string::npos)
            {
                result.hasQuery = true;
                result.query = authority.substr(queryPosition + 1);
                if (!isValidUriComponent(result.query, ":@/?"))
                    throw RequestError{"Invalid URI query"};

                authority.resize(queryPosition); // remove the query part
            }

            // RFC 3986, 3.3. Path
            const auto pathPosition = authority.find('/');
            if (pathPosition != std::string::npos)
            {
                // RFC 3986, 3.3. Path
                result.path = authority.substr(pathPosition);
                if (!isValidUriComponent(result.path, ":@/"))
                    throw RequestError{"Invalid URI path"};

                authority.resize(pathPosition);
            }
            else
                result.path = "/";

            // RFC 3986, 3.2.1. User Information
            std::string userinfo;
            const auto hostPosition = authority.find('@');
            if (hostPosition != std::string::npos)
            {
                result.hasUserInfo = true;
                userinfo = authority.substr(0, hostPosition);
                if (!isValidUriComponent(userinfo, ":"))
                    throw RequestError{"Invalid URI user information"};

                const auto passwordPosition = userinfo.find(':');
                if (passwordPosition != std::string::npos)
                {
                    result.user = decodeUriComponent(userinfo.substr(0, passwordPosition));
                    result.password = decodeUriComponent(userinfo.substr(passwordPosition + 1));
                }
                else
                    result.user = decodeUriComponent(userinfo);

                if (!isValidUriCredentials(result.user, result.password))
                    throw RequestError{"Invalid URI credentials"};

                result.host = authority.substr(hostPosition + 1);
            }
            else
                result.host = authority;

            // RFC 3986, 3.2.2. Host
            if (result.host.empty())
                throw RequestError{"Invalid request host"};

            if (result.host.front() == '[')
            {
                const auto bracketPosition = result.host.find(']');
                if (bracketPosition == std::string::npos)
                    throw RequestError{"Invalid IP literal"};

                const auto address = result.host.substr(1, bracketPosition - 1);
                if (!isValidIpv6Address(address))
                    throw RequestError{"Invalid or unsupported IP literal"};

                if (bracketPosition + 1 < result.host.size())
                {
                    if (result.host[bracketPosition + 1] != ':')
                        throw RequestError{"Invalid request host"};

                    // RFC 3986, 3.2.3. Port
                    result.port = result.host.substr(bracketPosition + 2);
                }

                // Keep the address unbracketed for getaddrinfo().
                result.host = address;
            }
            else
            {
                const auto portPosition = result.host.find(':');
                if (portPosition != std::string::npos)
                {
                    // RFC 3986, 3.2.3. Port
                    result.port = result.host.substr(portPosition + 1);
                    result.host.resize(portPosition);
                }

                result.host = normalizeUriHost(result.host);
            }

            if (!isValidUriPort(result.port))
                throw RequestError{"Invalid request port"};

            return result;
        }

        // RFC 7230, 2.6. Protocol Versioning
        template <class Iterator>
        std::pair<Iterator, Version> parseVersion(const Iterator begin, const Iterator end)
        {
            auto i = begin;

            if (i == end || *i++ != 'H')
                throw ResponseError{"Invalid HTTP version"};
            if (i == end || *i++ != 'T')
                throw ResponseError{"Invalid HTTP version"};
            if (i == end || *i++ != 'T')
                throw ResponseError{"Invalid HTTP version"};
            if (i == end || *i++ != 'P')
                throw ResponseError{"Invalid HTTP version"};
            if (i == end || *i++ != '/')
                throw ResponseError{"Invalid HTTP version"};

            if (i == end)
                throw ResponseError{"Invalid HTTP version"};

            const auto majorVersion = digitToUint<std::uint16_t>(*i++);

            if (i == end || *i++ != '.')
                throw ResponseError{"Invalid HTTP version"};

            if (i == end)
                throw ResponseError{"Invalid HTTP version"};

            const auto minorVersion = digitToUint<std::uint16_t>(*i++);

            return {i, Version{majorVersion, minorVersion}};
        }

        // RFC 7230, 3.1.2. Status Line
        template <class Iterator>
        std::pair<Iterator, std::uint16_t> parseStatusCode(const Iterator begin, const Iterator end)
        {
            std::uint16_t result = 0;

            auto i = begin;
            while (i != end && isDigitChar(*i))
                result = static_cast<std::uint16_t>(result * 10U) + digitToUint<std::uint16_t>(*i++);

            if (std::distance(begin, i) != 3)
                throw ResponseError{"Invalid status code"};

            return {i, result};
        }

        // RFC 7230, 3.1.2. Status Line
        template <class Iterator>
        std::pair<Iterator, std::string> parseReasonPhrase(const Iterator begin, const Iterator end)
        {
            std::string result;

            auto i = begin;
            for (; i != end && (isWhiteSpaceChar(*i) || isVisibleChar(*i) || isObsoleteTextChar(*i)); ++i)
                result.push_back(static_cast<char>(*i));

            return {i, std::move(result)};
        }

        // RFC 7230, 3.2.6. Field Value Components
        template <class Iterator>
        std::pair<Iterator, std::string> parseToken(const Iterator begin, const Iterator end)
        {
            std::string result;

            auto i = begin;
            for (; i != end && isTokenChar(*i); ++i)
                result.push_back(static_cast<char>(*i));

            if (result.empty())
                throw ResponseError{"Invalid token"};

            return {i, std::move(result)};
        }

        // RFC 7230, 3.2. Header Fields
        template <class Iterator>
        std::pair<Iterator, std::string> parseFieldValue(const Iterator begin, const Iterator end)
        {
            std::string result;

            auto i = begin;
            for (; i != end && (isWhiteSpaceChar(*i) || isVisibleChar(*i) || isObsoleteTextChar(*i)); ++i)
                result.push_back(static_cast<char>(*i));

            // trim white spaces
            result.erase(std::find_if(result.rbegin(), result.rend(), [](const char c) noexcept {
                return !isWhiteSpaceChar(c);
            }).base(), result.end());

            return {i, std::move(result)};
        }

        // RFC 7230, 3.2. Header Fields
        template <class Iterator>
        std::pair<Iterator, std::string> parseFieldContent(const Iterator begin, const Iterator end)
        {
            std::string result;

            auto i = begin;

            for (;;)
            {
                const auto fieldValueResult = parseFieldValue(i, end);
                i = fieldValueResult.first;
                result += fieldValueResult.second;

                // Handle obsolete fold as per RFC 7230, 3.2.4. Field Parsing
                // Obsolete folding is known as linear white space (LWS) in RFC 2616, 2.2 Basic Rules
                auto obsoleteFoldIterator = i;
                if (obsoleteFoldIterator == end || *obsoleteFoldIterator++ != '\r')
                    break;

                if (obsoleteFoldIterator == end || *obsoleteFoldIterator++ != '\n')
                    break;

                if (obsoleteFoldIterator == end || !isWhiteSpaceChar(*obsoleteFoldIterator++))
                    break;

                result.push_back(' ');
                i = obsoleteFoldIterator;
            }

            return {i, std::move(result)};
        }

        // RFC 7230, 3.2. Header Fields
        template <class Iterator>
        std::pair<Iterator, HeaderField> parseHeaderField(const Iterator begin, const Iterator end)
        {
            const auto tokenResult = parseToken(begin, end);
            auto i = tokenResult.first;
            const auto fieldName = toLower(tokenResult.second);

            if (i == end || *i++ != ':')
                throw ResponseError{"Invalid header"};

            i = skipWhiteSpaces(i, end);

            const auto valueResult = parseFieldContent(i, end);
            i = valueResult.first;
            const auto fieldValue = std::move(valueResult.second);

            if (i == end || *i++ != '\r')
                throw ResponseError{"Invalid header"};

            if (i == end || *i++ != '\n')
                throw ResponseError{"Invalid header"};

            return {i, {std::move(fieldName), std::move(fieldValue)}};
        }

        // RFC 7230, 3.1.2. Status Line
        template <class Iterator>
        std::pair<Iterator, Status> parseStatusLine(const Iterator begin, const Iterator end)
        {
            const auto versionResult = parseVersion(begin, end);
            auto i = versionResult.first;

            if (i == end || *i++ != ' ')
                throw ResponseError{"Invalid status line"};

            const auto statusCodeResult = parseStatusCode(i, end);
            i = statusCodeResult.first;

            if (i == end || *i++ != ' ')
                throw ResponseError{"Invalid status line"};

            const auto reasonPhraseResult = parseReasonPhrase(i, end);
            i = reasonPhraseResult.first;

            if (i == end || *i++ != '\r')
                throw ResponseError{"Invalid status line"};

            if (i == end || *i++ != '\n')
                throw ResponseError{"Invalid status line"};

            return {i, Status{
                versionResult.second,
                statusCodeResult.second,
                std::move(reasonPhraseResult.second)
            }};
        }

        // RFC 7230, 4.1. Chunked Transfer Coding
        template <typename T, class Iterator, typename std::enable_if<std::is_unsigned<T>::value>::type* = nullptr>
        T stringToUint(const Iterator begin, const Iterator end)
        {
            if (begin == end)
                throw ResponseError{"Empty numeric value"};

            T result = 0;
            for (auto i = begin; i != end; ++i)
            {
                const auto digit = digitToUint<T>(*i);
                if (result > ((std::numeric_limits<T>::max)() - digit) / 10U)
                    throw ResponseError{"Integer overflow"};

                result = T(10U) * result + digit;
            }

            return result;
        }

        template <typename T, class Iterator, typename std::enable_if<std::is_unsigned<T>::value>::type* = nullptr>
        T hexStringToUint(const Iterator begin, const Iterator end)
        {
            if (begin == end)
                throw ResponseError{"Empty numeric value"};

            T result = 0;
            for (auto i = begin; i != end; ++i)
            {
                const auto digit = hexDigitToUint<T>(*i);
                if (result > ((std::numeric_limits<T>::max)() - digit) / 16U)
                    throw ResponseError{"Integer overflow"};

                result = T(16U) * result + digit;
            }

            return result;
        }

        // RFC 9112, 7.1.1. Chunk Extensions
        template <class Iterator>
        std::size_t parseChunkSize(const Iterator begin, const Iterator end)
        {
            auto i = begin;
            for (; i != end && (isDigitChar(*i) ||
                 (*i >= 'A' && *i <= 'F') || (*i >= 'a' && *i <= 'f')); ++i) {}

            const auto size = hexStringToUint<std::size_t>(begin, i);

            // Validate and ignore chunk extensions.
            while (i != end)
            {
                i = skipWhiteSpaces(i, end);
                if (i == end || *i++ != ';')
                    throw ResponseError{"Invalid chunk extension"};

                i = skipWhiteSpaces(i, end);
                const auto nameBegin = i;
                for (; i != end && isTokenChar(*i); ++i) {}

                if (i == nameBegin)
                    throw ResponseError{"Invalid chunk extension"};

                auto value = skipWhiteSpaces(i, end);
                if (value != end && *value == '=')
                {
                    i = skipWhiteSpaces(++value, end);
                    if (i == end)
                        throw ResponseError{"Invalid chunk extension"};

                    if (*i == '"')
                    {
                        ++i;
                        for (;;)
                        {
                            if (i == end)
                                throw ResponseError{"Invalid chunk extension"};

                            auto c = *i++;
                            if (c == '"') break;

                            if (c == '\\')
                            {
                                if (i == end)
                                    throw ResponseError{"Invalid chunk extension"};

                                c = *i++;
                            }

                            if (!isWhiteSpaceChar(c) && !isVisibleChar(c) && !isObsoleteTextChar(c))
                                throw ResponseError{"Invalid chunk extension"};
                        }
                    }
                    else
                    {
                        const auto valueBegin = i;
                        for (; i != end && isTokenChar(*i); ++i) {}

                        if (i == valueBegin)
                            throw ResponseError{"Invalid chunk extension"};
                    }
                }
            }

            return size;
        }

        // RFC 9112, 6.3. Message Body Length
        inline std::size_t parseContentLength(const std::string& fieldValue)
        {
            std::size_t contentLength = 0U;
            bool received = false;
            auto i = fieldValue.cbegin();
            const auto end = fieldValue.cend();

            for (;;)
            {
                const auto separator = std::find(i, end, ',');
                const auto begin = skipWhiteSpaces(i, separator);
                auto last = separator;
                while (last != begin && isWhiteSpaceChar(*(last - 1))) --last;

                const auto length = stringToUint<std::size_t>(begin, last);
                if (received && length != contentLength)
                    throw ResponseError{"Conflicting Content-Length values"};

                contentLength = length;
                received = true;
                if (separator == end) return contentLength;
                i = separator + 1;
            }
        }

        // RFC 9112, 6.1. Transfer-Encoding
        inline void parseTransferEncoding(const std::string& fieldValue, bool& chunked)
        {
            auto i = fieldValue.cbegin();
            const auto end = fieldValue.cend();

            for (;;)
            {
                const auto separator = std::find(i, end, ',');
                const auto begin = skipWhiteSpaces(i, separator);
                auto last = separator;
                while (last != begin && isWhiteSpaceChar(*(last - 1))) --last;

                // Ignore empty list members. Chunked is the only supported transfer coding.
                if (begin != last)
                {
                    const std::string coding(begin, last);
                    if (toLower(coding) != "chunked")
                        throw ResponseError{"Unsupported transfer encoding: " + coding};
                    if (chunked)
                        throw ResponseError{"Duplicate chunked transfer encoding"};

                    chunked = true;
                }

                if (separator == end) break;
                i = separator + 1;
            }
        }

        // RFC 3986, 2. Characters
        inline bool isValidUriComponent(const std::string& value, const std::string& additionalChars)
        {
            static const std::string uriChars = "-._~!$&'()*+,;=";

            const auto isHexDigit = [](const char c) noexcept {
                return isDigitChar(c) || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f');
            };

            for (std::size_t i = 0; i < value.size(); ++i)
            {
                const auto c = value[i];
                if (isAlphaChar(c) || isDigitChar(c) ||
                    (c != '\0' && (uriChars.find(c) != std::string::npos ||
                                   additionalChars.find(c) != std::string::npos)))
                    continue;

                if (c != '%' || value.size() - i < 3 ||
                    !isHexDigit(value[i + 1]) || !isHexDigit(value[i + 2]))
                    return false;

                i += 2;
            }

            return true;
        }

        // RFC 9112, 3. Request Line
        inline std::string encodeRequestLine(const std::string& method, const std::string& target)
        {
            if (method.empty() || !std::all_of(method.begin(), method.end(), [](const char c) noexcept {
                return isTokenChar(c);
            }))
                throw RequestError{"Invalid request method"};

            if (target.empty() || (target.front() != '/' && !(method == "OPTIONS" && target == "*")) ||
                !isValidUriComponent(target, ":@/?"))
                throw RequestError{"Invalid request target"};

            return method + " " + target + " HTTP/1.1\r\n";
        }

        // RFC 7230, 3.2. Header Fields
        inline std::string encodeHeaderFields(const HeaderFields& headerFields)
        {
            std::string result;
            for (const auto& headerField : headerFields)
            {
                if (headerField.first.empty())
                    throw RequestError{"Invalid header field name"};

                for (const auto c : headerField.first)
                    if (!isTokenChar(c))
                        throw RequestError{"Invalid header field name"};

                for (const auto c : headerField.second)
                    if (!isWhiteSpaceChar(c) && !isVisibleChar(c) && !isObsoleteTextChar(c))
                        throw RequestError{"Invalid header field value"};

                result += headerField.first + ": " + headerField.second + "\r\n";
            }

            return result;
        }

        // RFC 4648, 4. Base 64 Encoding
        template <class Iterator>
        std::string encodeBase64(const Iterator begin, const Iterator end)
        {
            constexpr std::array<char, 64> chars{
                'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M',
                'N', 'O', 'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z',
                'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm',
                'n', 'o', 'p', 'q', 'r', 's', 't', 'u', 'v', 'w', 'x', 'y', 'z',
                '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', '+', '/'
            };

            std::string result;
            std::size_t c = 0;
            std::array<std::uint8_t, 3> charArray;

            for (auto i = begin; i != end; ++i)
            {
                charArray[c++] = static_cast<std::uint8_t>(*i);
                if (c == 3)
                {
                    result += chars[static_cast<std::uint8_t>((charArray[0] & 0xFC) >> 2)];
                    result += chars[static_cast<std::uint8_t>(((charArray[0] & 0x03) << 4) + ((charArray[1] & 0xF0) >> 4))];
                    result += chars[static_cast<std::uint8_t>(((charArray[1] & 0x0F) << 2) + ((charArray[2] & 0xC0) >> 6))];
                    result += chars[static_cast<std::uint8_t>(charArray[2] & 0x3f)];
                    c = 0;
                }
            }

            if (c)
            {
                result += chars[static_cast<std::uint8_t>((charArray[0] & 0xFC) >> 2)];

                if (c == 1)
                    result += chars[static_cast<std::uint8_t>((charArray[0] & 0x03) << 4)];
                else // c == 2
                {
                    result += chars[static_cast<std::uint8_t>(((charArray[0] & 0x03) << 4) + ((charArray[1] & 0xF0) >> 4))];
                    result += chars[static_cast<std::uint8_t>((charArray[1] & 0x0F) << 2)];
                }

                while (++c < 4) result += '='; // padding
            }

            return result;
        }

        inline std::vector<std::uint8_t> encodeHtml(const Uri& uri,
                                                    const std::string& method,
                                                    const std::vector<uint8_t>& body,
                                                    HeaderFields headerFields)
        {
            if (toLower(uri.scheme) != "http")
                throw RequestError{"Only HTTP scheme is supported"};

            if (method == "CONNECT")
                throw RequestError{"HTTP CONNECT tunnels are not supported"};

            // RFC 7230, 5.3. Request Target
            const std::string requestTarget = (uri.path.empty() ? "/" : uri.path) +
                ((uri.hasQuery || !uri.query.empty()) ? '?' + uri.query : "");

            const bool uriAuthorization = uri.hasUserInfo || !uri.user.empty() || !uri.password.empty();
            if (uriAuthorization && !isValidUriCredentials(uri.user, uri.password))
                throw RequestError{"Invalid URI credentials"};
            bool authorizationReceived = uriAuthorization;
            bool connectionClose = false;
            for (const auto& headerField : headerFields)
            {
                const auto fieldName = toLower(headerField.first);
                if (fieldName == "host" || fieldName == "content-length")
                    throw RequestError{"Request header is generated automatically: " + headerField.first};

                if (fieldName == "transfer-encoding")
                    throw RequestError{"Request transfer encoding is not supported"};

                if (fieldName == "authorization")
                {
                    if (authorizationReceived)
                        throw RequestError{"Duplicate Authorization header"};

                    authorizationReceived = true;
                }

                if (fieldName == "connection")
                {
                    // Connection options must not remove end-to-end framing or routing fields.
                    auto i = headerField.second.cbegin();
                    const auto end = headerField.second.cend();
                    for (;;)
                    {
                        const auto separator = std::find(i, end, ',');
                        const auto begin = skipWhiteSpaces(i, separator);
                        auto last = separator;
                        while (last != begin && isWhiteSpaceChar(*(last - 1))) --last;

                        if (begin != last)
                        {
                            if (!std::all_of(begin, last, [](const char c) noexcept {
                                return isTokenChar(c);
                            }))
                                throw RequestError{"Invalid Connection option"};

                            const auto option = toLower(std::string(begin, last));
                            if (option == "host" || option == "content-length" ||
                                option == "transfer-encoding" || option == "authorization")
                                throw RequestError{"Invalid Connection option"};

                            if (option == "close") connectionClose = true;
                        }

                        if (separator == end) break;
                        i = separator + 1;
                    }
                }
            }

            // RFC 9112, 3.2. Host
            const auto host = normalizeUriHost(uri.host);
            const auto hostField = host.find(':') != std::string::npos ? '[' + host + ']' : host;

            if (!isValidUriPort(uri.port))
                throw RequestError{"Invalid request port"};

            headerFields.push_back({"Host", hostField + (uri.port.empty() ? "" : ':' + uri.port)});

            // RFC 7230, 3.3.2. Content-Length
            headerFields.push_back({"Content-Length", std::to_string(body.size())});

            // RFC 9112, 9.3. Persistence
            if (!connectionClose)
                headerFields.push_back({"Connection", "close"});

            // RFC 7617, 2. The 'Basic' Authentication Scheme
            if (uriAuthorization)
            {
                std::string userinfo = uri.user + ':' + uri.password;
                headerFields.push_back({"Authorization", "Basic " + encodeBase64(userinfo.begin(), userinfo.end())});
            }

            const auto headerData = encodeRequestLine(method, requestTarget) +
                encodeHeaderFields(headerFields) +
                "\r\n";

            std::vector<uint8_t> result(headerData.begin(), headerData.end());
            result.insert(result.end(), body.begin(), body.end());

            return result;
        }
    }

    class Request final
    {
    public:
        explicit Request(const std::string& uriString,
                         const InternetProtocol protocol = InternetProtocol::v4,
                         const ResponseLimits limits = {}):
            internetProtocol{protocol},
            uri{parseUri(uriString.begin(), uriString.end())},
            responseLimits{limits}
        {
        }

        Response send(const std::string& method = "GET",
                      const std::string& body = "",
                      const HeaderFields& headerFields = {},
                      const std::chrono::milliseconds timeout = std::chrono::milliseconds{-1})
        {
            return send(method,
                        std::vector<uint8_t>(body.begin(), body.end()),
                        headerFields,
                        timeout);
        }

        Response send(const std::string& method,
                      const std::vector<uint8_t>& body,
                      const HeaderFields& headerFields = {},
                      const std::chrono::milliseconds timeout = std::chrono::milliseconds{-1})
        {
            const auto stopTime = std::chrono::steady_clock::now() + timeout;

            const auto requestData = encodeHtml(uri, method, body, headerFields);

            addrinfo hints = {};
            hints.ai_family = getAddressFamily(internetProtocol);
            hints.ai_socktype = SOCK_STREAM;

            const char* port = uri.port.empty() ? "80" : uri.port.c_str();

            addrinfo* info;
            if (getaddrinfo(uri.host.c_str(), port, &hints, &info) != 0)
#if defined(_WIN32) || defined(__CYGWIN__)
                throw std::system_error{WSAGetLastError(), winsock::errorCategory, "Failed to get address info of " + uri.host};
#else
                throw std::system_error{errno, std::system_category(), "Failed to get address info of " + uri.host};
#endif // defined(_WIN32) || defined(__CYGWIN__)

            const std::unique_ptr<addrinfo, decltype(&freeaddrinfo)> addressInfo{info, freeaddrinfo};


            if (!addressInfo)
                throw ResponseError{"No resolved addresses"};

            const auto getRemainingMilliseconds = [](const std::chrono::steady_clock::time_point time) noexcept -> std::int64_t {
                const auto now = std::chrono::steady_clock::now();
                const auto remainingTime = std::chrono::duration_cast<std::chrono::milliseconds>(time - now);
                return (remainingTime.count() > 0) ? remainingTime.count() : 0;
            };

            // Try each resolved address with a fresh socket.
            auto socket = [&]() -> Socket{
                for (auto address = addressInfo.get();; address = address->ai_next)
                {
                    Socket candidate{internetProtocol};
                    try
                    {
                        candidate.connect(address->ai_addr, static_cast<socklen_t>(address->ai_addrlen),
                                          (timeout.count() >= 0) ? getRemainingMilliseconds(stopTime) : -1);
                        return candidate;
                    }
                    catch (const std::system_error&)
                    {
                        if (!address->ai_next)
                            throw;

                        if (timeout.count() >= 0 && std::chrono::steady_clock::now() >= stopTime)
                            throw ResponseError{"Request timed out"};
                    }
                }
            }();

            auto remaining = requestData.size();
            auto sendData = requestData.data();

            // send the request
            while (remaining > 0)
            {
                const auto size = socket.send(sendData, remaining,
                                              (timeout.count() >= 0) ? getRemainingMilliseconds(stopTime) : -1);
                remaining -= size;
                sendData += size;
            }

            std::array<std::uint8_t, 4096> tempBuffer;
            constexpr std::array<std::uint8_t, 2> crlf = {'\r', '\n'};
            constexpr std::array<std::uint8_t, 4> headerEnd = {'\r', '\n', '\r', '\n'};
            Response response{};
            std::vector<std::uint8_t> responseData;
            bool parsingBody = false;
            bool contentLengthReceived = false;
            std::size_t contentLength = 0U;
            bool chunkedResponse = false;
            std::size_t expectedChunkSize = 0U;
            bool removeCrlfAfterChunk = false;
            bool parsingTrailers = false;
            std::size_t remainingHeaderSize = responseLimits.maxHeaderSize;
            std::size_t remainingTrailerSize = responseLimits.maxHeaderSize;
            std::size_t headerSearchOffset = 0U;
            std::size_t chunkSizeSearchOffset = 0U;
            std::size_t trailerSearchOffset = 0U;

            // read the response
            for (;;)
            {
                const auto size = socket.recv(tempBuffer.data(), tempBuffer.size(),
                                              (timeout.count() >= 0) ? getRemainingMilliseconds(stopTime) : -1);
                if (size == 0) // disconnected
                {
                    if (!parsingBody)
                        throw ResponseError{"Connection closed before complete response headers"};

                    // Only final responses that may contain a body reach this point.

                    // A completed chunked response also requires the final empty trailer line.
                    if (parsingTrailers)
                        throw ResponseError{"Connection closed before complete response trailers"};

                    if (chunkedResponse)
                        throw ResponseError{"Connection closed before final response chunk"};

                    if (contentLengthReceived && response.body.size() < contentLength)
                        throw ResponseError{"Connection closed before complete response body"};

                    // For a close-delimited response, EOF marks the end of the body.
                    return response;
                }

                responseData.insert(responseData.end(), tempBuffer.begin(), tempBuffer.begin() + size);
                while (!parsingBody)
                {
                    // RFC 7230, 3. Message Format
                    // Empty line indicates the end of the header section (RFC 7230, 2.1. Client/Server Messaging)
                    const auto endIterator = std::search(
                        responseData.cbegin() + static_cast<std::ptrdiff_t>(headerSearchOffset), responseData.cend(),
                        headerEnd.cbegin(), headerEnd.cend());
                    if (endIterator == responseData.cend())
                    {
                        if (responseLimits.maxHeaderSize != 0 && responseData.size() >= remainingHeaderSize)
                            throw ResponseError{"Response headers exceed size limit"};

                        // Only the last three bytes can start a delimiter split across receives.
                        headerSearchOffset = responseData.size() -
                            (std::min)(responseData.size(), headerEnd.size() - 1);
                        break; // wait for the remaining headers
                    }

                    if (responseLimits.maxHeaderSize != 0)
                    {
                        const auto headerSize = static_cast<std::size_t>(endIterator - responseData.cbegin()) +
                            headerEnd.size();
                        if (headerSize > remainingHeaderSize)
                            throw ResponseError{"Response headers exceed size limit"};

                        remainingHeaderSize -= headerSize;
                    }
                    headerSearchOffset = 0U;
                    const auto headerBeginIterator = responseData.cbegin();
                    const auto headerEndIterator = endIterator + 2;

                    const auto statusLineResult = parseStatusLine(headerBeginIterator, headerEndIterator);
                    auto i = statusLineResult.first;

                    response.status = std::move(statusLineResult.second);
                    response.headerFields.clear();

                    // RFC 9112, 6.3. Message Body Length
                    const auto statusCode = response.status.code;
                    const bool informational = statusCode >= 100 && statusCode < 200;
                    const bool connectTunnel = method == "CONNECT" && statusCode >= 200 && statusCode < 300;
                    const bool bodyless = informational ||
                        method == "HEAD" ||
                        statusCode == Status::NoContent ||
                        statusCode == Status::NotModified;
                    bool transferEncodingReceived = false;
                    bool contentLengthHeaderReceived = false;

                    while (i != headerEndIterator)
                    {
                        const auto headerFieldResult = parseHeaderField(i, headerEndIterator);
                        i = headerFieldResult.first;

                        const auto fieldName = std::move(headerFieldResult.second.first);
                        const auto fieldValue = std::move(headerFieldResult.second.second);

                        if (fieldName == "transfer-encoding")
                            transferEncodingReceived = true;
                        else if (fieldName == "content-length")
                            contentLengthHeaderReceived = true;

                        response.headerFields.push_back({std::move(fieldName), std::move(fieldValue)});

                    }

                    responseData.erase(responseData.cbegin(), headerEndIterator + 2);

                    if (statusCode == Status::SwitchingProtocol)
                        throw ResponseError{"HTTP protocol upgrades are not supported"};

                    // An informational response has no body. Read the next response,
                    // retaining any bytes already received from the same connection.
                    if (informational)
                        continue;

                    if (connectTunnel)
                        throw ResponseError{"HTTP CONNECT tunnels are not supported"};

                    if (bodyless)
                        return response;

                    // Determine framing only after all header fields have been received.
                    // RFC 9112, 6.3: reject ambiguous Transfer-Encoding and Content-Length.
                    if (transferEncodingReceived && contentLengthHeaderReceived)
                        throw ResponseError{"Both Transfer-Encoding and Content-Length received"};

                    if (transferEncodingReceived && response.status.version.major == 1 &&
                        response.status.version.minor == 0)
                        throw ResponseError{"Transfer-Encoding is not allowed in HTTP/1.0"};

                    for (const auto& headerField : response.headerFields)
                    {
                        if (headerField.first == "transfer-encoding")
                            parseTransferEncoding(headerField.second, chunkedResponse);
                        else if (headerField.first == "content-length")
                        {
                            const auto length = parseContentLength(headerField.second);
                            if (contentLengthReceived && length != contentLength)
                                throw ResponseError{"Conflicting Content-Length values"};

                            contentLength = length;
                            contentLengthReceived = true;
                        }
                    }

                    if (transferEncodingReceived && !chunkedResponse)
                        throw ResponseError{"Empty transfer encoding"};

                    if (responseLimits.maxBodySize != 0 && !chunkedResponse && contentLengthReceived &&
                        contentLength > responseLimits.maxBodySize)
                        throw ResponseError{"Response body exceeds size limit"};

                    parsingBody = true;
                }

                if (parsingBody)
                {
                    // The response framing has been established from the complete header section.
                    if (chunkedResponse)
                    {
                        // RFC 9112, 7.1. Chunked Transfer Coding
                        for (;;)
                        {
                            if (parsingTrailers)
                            {
                                const auto i = std::search(
                                    responseData.cbegin() + static_cast<std::ptrdiff_t>(trailerSearchOffset),
                                    responseData.cend(), crlf.cbegin(), crlf.cend());

                                if (i == responseData.cend())
                                {
                                    if (responseLimits.maxHeaderSize != 0 &&
                                        responseData.size() >= remainingTrailerSize)
                                        throw ResponseError{"Response trailers exceed size limit"};

                                    // Keep the last byte in the search range in case CRLF is split.
                                    trailerSearchOffset = responseData.empty() ? 0U : responseData.size() - 1;
                                    break;
                                }

                                if (responseLimits.maxHeaderSize != 0)
                                {
                                    const auto trailerLineSize = static_cast<std::size_t>(i - responseData.cbegin()) +
                                        crlf.size();
                                    if (trailerLineSize > remainingTrailerSize)
                                        throw ResponseError{"Response trailers exceed size limit"};

                                    remainingTrailerSize -= trailerLineSize;
                                }

                                trailerSearchOffset = 0U;

                                // The empty line terminates the entire chunked response.
                                if (i == responseData.cbegin())
                                    return response;

                                const auto trailerFieldResult = parseHeaderField(responseData.cbegin(), i + 2);
                                const auto& fieldName = trailerFieldResult.second.first;
                                if (fieldName == "content-length" || fieldName == "transfer-encoding")
                                    throw ResponseError{"Invalid framing field in response trailers"};

                                // RFC 9112, 7.1.2: retain trailers separately from headers.
                                response.trailerFields.push_back(std::move(trailerFieldResult.second));
                                responseData.erase(responseData.cbegin(), i + 2);
                            }
                            else if (expectedChunkSize > 0)
                            {
                                const auto toWrite = (std::min)(expectedChunkSize, responseData.size());
                                response.body.insert(response.body.end(), responseData.begin(),
                                                     responseData.begin() + static_cast<std::ptrdiff_t>(toWrite));
                                responseData.erase(responseData.begin(),
                                                   responseData.begin() + static_cast<std::ptrdiff_t>(toWrite));
                                expectedChunkSize -= toWrite;

                                if (expectedChunkSize == 0) removeCrlfAfterChunk = true;
                                if (responseData.empty()) break;
                            }
                            else
                            {
                                if (removeCrlfAfterChunk)
                                {
                                    if (responseData.size() < 2) break;
                                    
                                    if (!std::equal(crlf.begin(), crlf.end(), responseData.begin()))
                                        throw ResponseError{"Invalid chunk"};

                                    removeCrlfAfterChunk = false;
                                    responseData.erase(responseData.begin(), responseData.begin() + 2);
                                }

                                const auto i = std::search(
                                    responseData.begin() + static_cast<std::ptrdiff_t>(chunkSizeSearchOffset),
                                    responseData.end(), crlf.begin(), crlf.end());

                                if (i == responseData.end())
                                {
                                    if (responseLimits.maxChunkSizeLineSize != 0 &&
                                        responseData.size() >= responseLimits.maxChunkSizeLineSize)
                                        throw ResponseError{"Chunk-size line exceeds size limit"};

                                    // Keep the last byte in the search range in case CRLF is split.
                                    chunkSizeSearchOffset = responseData.empty() ? 0U : responseData.size() - 1;
                                    break;
                                }

                                const auto chunkSizeLineSize = static_cast<std::size_t>(i - responseData.begin()) +
                                    crlf.size();
                                if (responseLimits.maxChunkSizeLineSize != 0 &&
                                    chunkSizeLineSize > responseLimits.maxChunkSizeLineSize)
                                    throw ResponseError{"Chunk-size line exceeds size limit"};

                                chunkSizeSearchOffset = 0U;
                                expectedChunkSize = parseChunkSize(responseData.begin(), i);
                                if (responseLimits.maxBodySize != 0 &&
                                    expectedChunkSize > responseLimits.maxBodySize - response.body.size())
                                    throw ResponseError{"Response body exceeds size limit"};

                                responseData.erase(responseData.begin(), i + 2);

                                if (expectedChunkSize == 0)
                                    parsingTrailers = true;
                            }
                        }
                    }
                    else
                    {
                        const auto toWrite = contentLengthReceived ?
                            (std::min)(contentLength - response.body.size(), responseData.size()) :
                            responseData.size();
                        if (responseLimits.maxBodySize != 0 &&
                            toWrite > responseLimits.maxBodySize - response.body.size())
                            throw ResponseError{"Response body exceeds size limit"};

                        response.body.insert(response.body.end(), responseData.begin(),
                                             responseData.begin() + static_cast<std::ptrdiff_t>(toWrite));
                        responseData.clear();

                        // got the whole content
                        if (contentLengthReceived && response.body.size() == contentLength)
                            return response;
                    }
                }
            }

            return response;
        }

    private:
#if defined(_WIN32) || defined(__CYGWIN__)
        winsock::Api winSock;
#endif // defined(_WIN32) || defined(__CYGWIN__)
        InternetProtocol internetProtocol;
        Uri uri;
        ResponseLimits responseLimits;
    };
}

#endif // HTTPREQUEST_HPP
