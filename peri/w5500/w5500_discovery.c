#include "peri/w5500/w5500_internal.h"
#include <string.h>


// Discovery responder on socket 2 (UDP, 1 kB buffer): each received datagram is handed to dev->discovery_answer, a
// returned text is sent back to the sender. The socket is opened as soon as the link is up and the device has an address.
#define DISCOVERY_SOCKET        2
#define DISCOVERY_BLOCK_SREG    (1 + 4 * DISCOVERY_SOCKET)
#define DISCOVERY_BLOCK_TX      (2 + 4 * DISCOVERY_SOCKET)
#define DISCOVERY_BLOCK_RX      (3 + 4 * DISCOVERY_SOCKET)
#define DISCOVERY_CHECK_US      50000u      // the socket is checked every 50 ms (limits the SPI accesses)
#define DISCOVERY_SEND_US       300000u     // waiting time for SEND_OK (ARP of the sender)
#define DISCOVERY_REQUEST_MAX   64
#define DISCOVERY_ANSWER_MAX    256


// ======================= SOCKET 2 =======================
static uint8_t sock_read8(w5500_t *dev, uint16_t address){
    uint8_t value = 0;
    w5500_priv_read(dev, DISCOVERY_BLOCK_SREG, address, &value, 1);
    return value;
}


static void sock_write8(w5500_t *dev, uint16_t address, uint8_t value){
    w5500_priv_write(dev, DISCOVERY_BLOCK_SREG, address, &value, 1);
}


static uint16_t sock_read16(w5500_t *dev, uint16_t address){
    uint8_t data[2] = {0};
    // 16 bit counters are read until two values are equal (datasheet)
    uint16_t value = 0, check = 0;
    for(uint8_t idx = 0; idx < 10; idx++){
        w5500_priv_read(dev, DISCOVERY_BLOCK_SREG, address, data, 2);
        check = (uint16_t)((data[0] << 8) | data[1]);
        if(idx > 0 && check == value){
            break;
        }
        value = check;
    }
    return value;
}


static void sock_write16(w5500_t *dev, uint16_t address, uint16_t value){
    uint8_t data[2] = {(uint8_t)(value >> 8), (uint8_t)value};
    w5500_priv_write(dev, DISCOVERY_BLOCK_SREG, address, data, 2);
}


static void sock_command(w5500_t *dev, uint8_t command){
    sock_write8(dev, W5500_Sn_CR, command);
    uint64_t t_end = time_us_64() + 100000;
    while(sock_read8(dev, W5500_Sn_CR) != 0 && time_us_64() < t_end){
    }
}


static bool sock_open(w5500_t *dev){
    sock_command(dev, W5500_CMD_CLOSE);
    sock_write8(dev, W5500_Sn_MR, W5500_Sn_MR_UDP);     // broadcasts are received (BRDB not set)
    sock_write16(dev, W5500_Sn_PORT, dev->discovery_port);
    sock_command(dev, W5500_CMD_OPEN);
    sock_write8(dev, W5500_Sn_IR, 0xFF);
    return sock_read8(dev, W5500_Sn_SR) == W5500_SOCK_UDP;
}


static void sock_send(w5500_t *dev, const uint8_t ip[4], uint16_t port, const uint8_t *data, uint16_t length){
    w5500_priv_write(dev, DISCOVERY_BLOCK_SREG, W5500_Sn_DIPR, ip, 4);
    sock_write16(dev, W5500_Sn_DPORT, port);
    uint16_t ptr = sock_read16(dev, W5500_Sn_TX_WR);
    w5500_priv_write(dev, DISCOVERY_BLOCK_TX, ptr, data, length);
    sock_write16(dev, W5500_Sn_TX_WR, (uint16_t)(ptr + length));
    sock_command(dev, W5500_CMD_SEND);
    uint64_t t_end = time_us_64() + DISCOVERY_SEND_US;
    while(time_us_64() < t_end){
        uint8_t ir = sock_read8(dev, W5500_Sn_IR);
        if(ir & (W5500_IR_SEND_OK | W5500_IR_TIMEOUT)){
            sock_write8(dev, W5500_Sn_IR, W5500_IR_SEND_OK | W5500_IR_TIMEOUT);
            return;
        }
    }
}


// ======================= INTERNAL FUNCS (SHARED) =======================
void w5500_priv_discovery_step(w5500_t *dev){
    static uint64_t t_next = 0;
    uint64_t now = time_us_64();
    if(now < t_next){
        return;
    }
    t_next = now + DISCOVERY_CHECK_US;
    if(!dev->link_up || dev->discovery_answer == NULL || (dev->ip[0] | dev->ip[1] | dev->ip[2] | dev->ip[3]) == 0){
        return;
    }
    if(sock_read8(dev, W5500_Sn_SR) != W5500_SOCK_UDP){
        sock_open(dev);     // after the init, a reset of the chip or a closed socket
        return;
    }
    // Each datagram in the RX buffer: 8 bytes header (IP, port, length) and the data
    for(uint8_t num = 0; num < 4 && sock_read16(dev, W5500_Sn_RX_RSR) >= 8; num++){
        uint16_t ptr = sock_read16(dev, W5500_Sn_RX_RD);
        uint8_t header[8];
        w5500_priv_read(dev, DISCOVERY_BLOCK_RX, ptr, header, 8);
        uint16_t length = (uint16_t)((header[6] << 8) | header[7]);
        uint8_t request[DISCOVERY_REQUEST_MAX];
        uint16_t length_read = (length > sizeof(request)) ? sizeof(request) : length;
        w5500_priv_read(dev, DISCOVERY_BLOCK_RX, (uint16_t)(ptr + 8), request, length_read);
        sock_write16(dev, W5500_Sn_RX_RD, (uint16_t)(ptr + 8 + length));
        sock_command(dev, W5500_CMD_RECV);

        char answer[DISCOVERY_ANSWER_MAX];
        size_t length_answer = dev->discovery_answer(dev, request, length_read, answer, sizeof(answer));
        if(length_answer > 0 && length_answer <= sizeof(answer)){
            uint16_t port = (uint16_t)((header[4] << 8) | header[5]);
            sock_send(dev, header, port, (const uint8_t *)answer, (uint16_t)length_answer);
        }
    }
}
