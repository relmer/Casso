#include "Pch.h"

#include "Seams/Win32TcpStream.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  TcpStreamTests
//
//  Win32TcpStream over real Winsock on 127.0.0.1: a connect that gets no
//  answer ends at a stop, and a listening stream set to drop does not block
//  its writer when the client stops reading.
//
////////////////////////////////////////////////////////////////////////////////

namespace TcpStreamTests
{
    //  A port of this PC that no program uses, picked by Windows. While the
    //  object exists, its socket is bound to the port and doesn't listen.
    class UnusedPort
    {
    public:

        UnusedPort()
        {
            WSADATA      data = {};
            sockaddr_in  at   = {};
            int          size = sizeof (at);



            Assert::AreEqual (0, WSAStartup (MAKEWORD (2, 2), &data));

            m_socket = ::socket (AF_INET, SOCK_STREAM, IPPROTO_TCP);
            Assert::IsTrue (m_socket != INVALID_SOCKET);

            at.sin_family = AF_INET;
            Assert::AreEqual (1, inet_pton (AF_INET, "127.0.0.1", &at.sin_addr));
            Assert::AreEqual (0, ::bind (m_socket, (const sockaddr *) &at, sizeof (at)));
            Assert::AreEqual (0, getsockname (m_socket, (sockaddr *) &at, &size));

            m_port = ntohs (at.sin_port);
        }



        ~UnusedPort()
        {
            Release();
            WSACleanup();
        }



        UnusedPort (const UnusedPort &)             = delete;
        UnusedPort & operator= (const UnusedPort &) = delete;



        uint16_t GetPort() const
        {
            return m_port;
        }



        //  Closes the socket, so a stream can listen on the port.
        void Release()
        {
            if (m_socket != INVALID_SOCKET)
            {
                closesocket (m_socket);
                m_socket = INVALID_SOCKET;
            }
        }


    private:

        SOCKET    m_socket = INVALID_SOCKET;
        uint16_t  m_port   = 0;
    };


    TEST_CLASS (TcpStreamTests)
    {
    public:

        //  A connect to a closed port of this PC fails after about two
        //  seconds, which a stop cuts short.
        TEST_METHOD (AStop_EndsAConnectThatGetsNoAnswer)
        {
            UnusedPort         closed;
            Win32TcpStream     stream;
            std::stop_source   source;
            HRESULT            hr      = S_OK;
            ULONGLONG          started = GetTickCount64();
            ULONGLONG          elapsed = 0;
            std::thread        stopper ([&source] ()
            {
                Sleep (200);
                source.request_stop();
            });



            hr      = stream.Connect ("127.0.0.1", closed.GetPort(), source.get_token());
            elapsed = GetTickCount64() - started;
            stopper.join();

            Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_CANCELLED), hr);
            Assert::IsTrue (elapsed < 1000, L"well before the system's refusal");
        }


        //  A client that never reads fills the socket's buffers; the writes
        //  after that are dropped, and none of them blocks.
        TEST_METHOD (ADroppingStream_DoesNotBlockWhenTheClientStopsReading)
        {
            constexpr DWORD  kAcceptMs = 5000;

            UnusedPort         port;
            Win32TcpStream     stream;
            SOCKET             client  = INVALID_SOCKET;
            sockaddr_in        to      = {};
            int                buffer  = 4096;
            std::vector<Byte>  chunk (64 * 1024, 0x5A);
            Byte               first   = 0;
            size_t             read    = 0;
            ULONGLONG          started = 0;
            int                i       = 0;



            port.Release();
            stream.SetDropWhenFull (true);
            Assert::AreEqual (S_OK, stream.Listen ("127.0.0.1", port.GetPort()));

            client = ::socket (AF_INET, SOCK_STREAM, IPPROTO_TCP);
            Assert::IsTrue (client != INVALID_SOCKET);
            Assert::AreEqual (0, setsockopt (client, SOL_SOCKET, SO_RCVBUF, (const char *) &buffer, sizeof (buffer)));

            to.sin_family = AF_INET;
            to.sin_port   = htons (port.GetPort());
            Assert::AreEqual (1, inet_pton (AF_INET, "127.0.0.1", &to.sin_addr));
            Assert::AreEqual (0, ::connect (client, (const sockaddr *) &to, sizeof (to)));

            //  The stream has accepted the client once a byte from it arrives.
            Assert::AreEqual (1, ::send (client, "A", 1, 0));
            Assert::AreEqual (S_OK, stream.Read (&first, 1, kAcceptMs, read));
            Assert::AreEqual ((size_t) 1, read);

            started = GetTickCount64();

            for (i = 0; i < 32; i++)
            {
                Assert::AreEqual (S_OK, stream.Write (chunk.data(), chunk.size()));
            }

            Assert::IsTrue (GetTickCount64() - started < 5000, L"two megabytes, most of them dropped, in moments");

            closesocket (client);
            stream.Close();
        }
    };
}
