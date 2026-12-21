//
// network tests
// to be used with nettest.py (run outside of qemu)
//

#include "../kernel/types.h"
#include "../kernel/net.h"
#include "../kernel/stat.h"
#include "../user/user.h"
int
main(int argc, char *argv[])
{
    printf("txone: sending one packet\n");

    uint32 dst = 0x0A000202;
    int dport = 2560;
    char buf[5] = {'t', 'x', 'o', 'n', 'e'};

    if (send(2003, dst, dport, buf, 5) < 0) {
        printf("txone: send() failed\n");
        exit(1);
    }

    printf("txone: OK\n");
    exit(0);
}