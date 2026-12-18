// T239.4.2 Mac test: the one call https_board.cc makes of NetworkInterface (an interface with link and address, or none).
#pragma once
class NetworkInterface {
public:
    static NetworkInterface *DoWeHaveLink(void);
};
