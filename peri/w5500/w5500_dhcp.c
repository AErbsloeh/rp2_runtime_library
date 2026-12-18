#include "peri/w5500/w5500_internal.h"
#include <string.h>

// DHCP client (RFC 2131) on socket 1 of the W5500, used by w5500_tcp and w5500_udp with dev->use_dhcp.
// The state of the client is kept in this file, so DHCP works for one W5500 per firmware.
// The requests ask for broadcast answers (flag 0x8000), because the W5500 drops unicast packets to an address
// which is not its own yet. Received datagrams of other clients on port 68 are ignored (xid and MAC are checked).


// ======================= DEFINITIONS =======================
#define DHCP_SOCKET             1
#define DHCP_BLOCK_SREG         (1 + 4 * DHCP_SOCKET)
#define DHCP_BLOCK_TX           (2 + 4 * DHCP_SOCKET)
#define DHCP_BLOCK_RX           (3 + 4 * DHCP_SOCKET)
#define DHCP_PORT_CLIENT        68
#define DHCP_PORT_SERVER        67

#define DHCP_MSG_DISCOVER       1
#define DHCP_MSG_OFFER          2
#define DHCP_MSG_REQUEST        3
#define DHCP_MSG_ACK            5
#define DHCP_MSG_NAK            6

#define DHCP_OPT_PAD            0
#define DHCP_OPT_SUBNET         1
#define DHCP_OPT_ROUTER         3
#define DHCP_OPT_DNS            6
#define DHCP_OPT_HOSTNAME       12
#define DHCP_OPT_REQUESTED_IP   50
#define DHCP_OPT_LEASE_TIME     51
#define DHCP_OPT_MSG_TYPE       53
#define DHCP_OPT_SERVER_ID      54
#define DHCP_OPT_PARAM_LIST     55
#define DHCP_OPT_T1             58
#define DHCP_OPT_T2             59
#define DHCP_OPT_CLIENT_ID      61
#define DHCP_OPT_END            255

#define DHCP_MSG_SIZE           548     // BOOTP minimum is 300 bytes, 548 = 576 - IP header - UDP header
#define DHCP_REPLY_TIMEOUT_US   2000000u    // waiting time for OFFER / ACK
#define DHCP_RETRY_US           10000000u   // waiting time before the next DISCOVER after failed attempts
#define DHCP_RENEW_RETRY_US     10000000u   // waiting time between two renewals
#define DHCP_CHECK_US           20000u      // RX check while waiting for an answer (limits the SPI accesses)
#define DHCP_QUICK_ATTEMPTS     3

typedef enum {
    DHCP_STATE_INIT = 0,        // next DISCOVER at t_retry
    DHCP_STATE_SELECTING,       // DISCOVER sent, waiting for OFFER
    DHCP_STATE_REQUESTING,      // REQUEST sent, waiting for ACK
    DHCP_STATE_BOUND,           // lease, renewal at t_renew
    DHCP_STATE_RENEWING         // REQUEST for renewal sent (unicast, after t_rebind broadcast)
} dhcp_state_t;

typedef struct {
    uint8_t type;
    uint8_t yiaddr[4];
    uint8_t server[4];
    uint8_t subnet[4];
    uint8_t router[4];
    uint32_t lease_s;
    uint32_t t1_s;
    uint32_t t2_s;
    bool has_subnet;
    bool has_router;
    bool has_t1;
    bool has_t2;
} dhcp_reply_t;

/* State of the DHCP client: one W5500 with DHCP per firmware */
typedef struct {
    uint8_t state;
    uint32_t xid;
    uint8_t server[4];
    uint8_t offer_ip[4];
    uint8_t static_ip[4];
    uint8_t static_subnet[4];
    uint8_t static_gateway[4];
    uint64_t t_retry;
    uint64_t t_check;
    uint64_t t_fallback;
    uint64_t t_renew;
    uint64_t t_rebind;
    uint64_t t_expire;
    uint8_t attempts;
    bool link_last;
    bool prepared;
} dhcp_client_t;

static dhcp_client_t dhcp;

static const uint8_t ip_broadcast[4] = {255, 255, 255, 255};
static const uint8_t ip_zero[4] = {0, 0, 0, 0};


// ======================= SOCKET 1 =======================
static uint8_t sock_read8(w5500_t *dev, uint16_t address){
    uint8_t value = 0;
    w5500_priv_read(dev, DHCP_BLOCK_SREG, address, &value, 1);
    return value;
}


static void sock_write8(w5500_t *dev, uint16_t address, uint8_t value){
    w5500_priv_write(dev, DHCP_BLOCK_SREG, address, &value, 1);
}


static uint16_t sock_read16(w5500_t *dev, uint16_t address){
    uint8_t data[2] = {0};
    // 16 bit counters are read until two values are equal (datasheet)
    uint16_t value = 0, check = 0;
    for(uint8_t idx = 0; idx < 10; idx++){
        w5500_priv_read(dev, DHCP_BLOCK_SREG, address, data, 2);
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
    w5500_priv_write(dev, DHCP_BLOCK_SREG, address, data, 2);
}


static void sock_command(w5500_t *dev, uint8_t command){
    sock_write8(dev, W5500_Sn_CR, command);
    uint64_t t_end = time_us_64() + 100000;
    while(sock_read8(dev, W5500_Sn_CR) != 0 && time_us_64() < t_end){
    }
}


static bool sock_open(w5500_t *dev){
    if(sock_read8(dev, W5500_Sn_SR) == W5500_SOCK_UDP){
        return true;
    }
    sock_command(dev, W5500_CMD_CLOSE);
    sock_write8(dev, W5500_Sn_MR, W5500_Sn_MR_UDP);
    sock_write16(dev, W5500_Sn_PORT, DHCP_PORT_CLIENT);
    sock_command(dev, W5500_CMD_OPEN);
    sock_write8(dev, W5500_Sn_IR, 0xFF);
    return sock_read8(dev, W5500_Sn_SR) == W5500_SOCK_UDP;
}


static bool sock_send(w5500_t *dev, const uint8_t ip[4], const uint8_t *data, uint16_t length){
    if(!sock_open(dev)){
        return false;
    }
    w5500_priv_write(dev, DHCP_BLOCK_SREG, W5500_Sn_DIPR, ip, 4);
    sock_write16(dev, W5500_Sn_DPORT, DHCP_PORT_SERVER);
    uint16_t ptr = sock_read16(dev, W5500_Sn_TX_WR);
    w5500_priv_write(dev, DHCP_BLOCK_TX, ptr, data, length);
    sock_write16(dev, W5500_Sn_TX_WR, (uint16_t)(ptr + length));
    sock_command(dev, W5500_CMD_SEND);
    // Broadcast is sent at once, unicast needs ARP: wait for SEND_OK or TIMEOUT (at most 1 s)
    uint64_t t_end = time_us_64() + 1000000;
    while(time_us_64() < t_end){
        uint8_t ir = sock_read8(dev, W5500_Sn_IR);
        if(ir & (W5500_IR_SEND_OK | W5500_IR_TIMEOUT)){
            sock_write8(dev, W5500_Sn_IR, W5500_IR_SEND_OK | W5500_IR_TIMEOUT);
            return (ir & W5500_IR_SEND_OK) != 0;
        }
    }
    return false;
}


/* Reads one received datagram (at most max_length bytes, the rest is discarded), returns its length or 0 */
static uint16_t sock_recv(w5500_t *dev, uint8_t *data, uint16_t max_length){
    if(sock_read16(dev, W5500_Sn_RX_RSR) < 8){
        return 0;
    }
    uint16_t ptr = sock_read16(dev, W5500_Sn_RX_RD);
    uint8_t header[8];
    w5500_priv_read(dev, DHCP_BLOCK_RX, ptr, header, 8);
    uint16_t length = (uint16_t)((header[6] << 8) | header[7]);
    uint16_t length_read = (length > max_length) ? max_length : length;
    w5500_priv_read(dev, DHCP_BLOCK_RX, (uint16_t)(ptr + 8), data, length_read);
    sock_write16(dev, W5500_Sn_RX_RD, (uint16_t)(ptr + 8 + length));
    sock_command(dev, W5500_CMD_RECV);
    return length_read;
}


/* Discards all received datagrams (e.g. answers to other clients, which arrived while the lease was valid) */
static void sock_flush(w5500_t *dev){
    uint16_t size = sock_read16(dev, W5500_Sn_RX_RSR);
    if(size > 0){
        uint16_t ptr = sock_read16(dev, W5500_Sn_RX_RD);
        sock_write16(dev, W5500_Sn_RX_RD, (uint16_t)(ptr + size));
        sock_command(dev, W5500_CMD_RECV);
    }
}


// ======================= MESSAGES =======================
static void put32(uint8_t *data, uint32_t value){
    data[0] = (uint8_t)(value >> 24);
    data[1] = (uint8_t)(value >> 16);
    data[2] = (uint8_t)(value >> 8);
    data[3] = (uint8_t)value;
}


static uint32_t get32(const uint8_t *data){
    return ((uint32_t)data[0] << 24) | ((uint32_t)data[1] << 16) | ((uint32_t)data[2] << 8) | data[3];
}


/* Sends DISCOVER or REQUEST. renewing: ciaddr = own address, without requested IP and server ID */
static bool dhcp_send(w5500_t *dev, uint8_t type, bool renewing, const uint8_t dest[4]){
    static uint8_t msg[DHCP_MSG_SIZE];
    memset(msg, 0, sizeof(msg));
    msg[0] = 1;                                     // op: request
    msg[1] = 1;                                     // htype: Ethernet
    msg[2] = 6;                                     // hlen
    put32(&msg[4], dhcp.xid);
    msg[10] = 0x80;                                 // flags: broadcast answer
    if(renewing){
        memcpy(&msg[12], dev->ip, 4);               // ciaddr
    }
    memcpy(&msg[28], dev->mac, 6);                  // chaddr
    put32(&msg[236], 0x63825363);                   // magic cookie

    uint16_t pos = 240;
    msg[pos++] = DHCP_OPT_MSG_TYPE; msg[pos++] = 1; msg[pos++] = type;
    msg[pos++] = DHCP_OPT_CLIENT_ID; msg[pos++] = 7; msg[pos++] = 1;
    memcpy(&msg[pos], dev->mac, 6); pos += 6;
    if(type == DHCP_MSG_REQUEST && !renewing){
        msg[pos++] = DHCP_OPT_REQUESTED_IP; msg[pos++] = 4;
        memcpy(&msg[pos], dhcp.offer_ip, 4); pos += 4;
        msg[pos++] = DHCP_OPT_SERVER_ID; msg[pos++] = 4;
        memcpy(&msg[pos], dhcp.server, 4); pos += 4;
    }
    const char *hostname = (dev->hostname != NULL && dev->hostname[0] != '\0') ? dev->hostname : "w5500";
    size_t name_length = strlen(hostname);
    if(name_length > 32){
        name_length = 32;
    }
    msg[pos++] = DHCP_OPT_HOSTNAME; msg[pos++] = (uint8_t)name_length;
    memcpy(&msg[pos], hostname, name_length); pos += (uint16_t)name_length;
    msg[pos++] = DHCP_OPT_PARAM_LIST; msg[pos++] = 6;
    msg[pos++] = DHCP_OPT_SUBNET; msg[pos++] = DHCP_OPT_ROUTER; msg[pos++] = DHCP_OPT_DNS;
    msg[pos++] = DHCP_OPT_LEASE_TIME; msg[pos++] = DHCP_OPT_T1; msg[pos++] = DHCP_OPT_T2;
    msg[pos++] = DHCP_OPT_END;
    // The message keeps the full size (minimum length of BOOTP: 300 bytes)
    return sock_send(dev, dest, msg, sizeof(msg));
}


/* Checks and parses a received message, returns false if it is not an answer for this client */
static bool dhcp_parse(w5500_t *dev, const uint8_t *msg, uint16_t length, dhcp_reply_t *reply){
    memset(reply, 0, sizeof(*reply));
    if(length < 241 || msg[0] != 2 || get32(&msg[4]) != dhcp.xid || memcmp(&msg[28], dev->mac, 6) != 0 ||
       get32(&msg[236]) != 0x63825363){
        return false;
    }
    memcpy(reply->yiaddr, &msg[16], 4);
    uint16_t pos = 240;
    while(pos < length && msg[pos] != DHCP_OPT_END){
        uint8_t option = msg[pos++];
        if(option == DHCP_OPT_PAD){
            continue;
        }
        if(pos >= length){
            break;
        }
        uint8_t option_length = msg[pos++];
        if(pos + option_length > length){
            break;
        }
        const uint8_t *value = &msg[pos];
        switch(option){
            case DHCP_OPT_MSG_TYPE: if(option_length >= 1){ reply->type = value[0]; } break;
            case DHCP_OPT_SUBNET: if(option_length >= 4){ memcpy(reply->subnet, value, 4); reply->has_subnet = true; } break;
            case DHCP_OPT_ROUTER: if(option_length >= 4){ memcpy(reply->router, value, 4); reply->has_router = true; } break;
            case DHCP_OPT_SERVER_ID: if(option_length >= 4){ memcpy(reply->server, value, 4); } break;
            case DHCP_OPT_LEASE_TIME: if(option_length >= 4){ reply->lease_s = get32(value); } break;
            case DHCP_OPT_T1: if(option_length >= 4){ reply->t1_s = get32(value); reply->has_t1 = true; } break;
            case DHCP_OPT_T2: if(option_length >= 4){ reply->t2_s = get32(value); reply->has_t2 = true; } break;
            default: break;
        }
        pos += option_length;
    }
    return reply->type != 0;
}


/* Returns the type of the next answer for this client (0: none), other datagrams are discarded */
static uint8_t dhcp_receive(w5500_t *dev, dhcp_reply_t *reply){
    static uint8_t msg[DHCP_MSG_SIZE];
    uint16_t length;
    while((length = sock_recv(dev, msg, sizeof(msg))) > 0){
        if(dhcp_parse(dev, msg, length, reply)){
            return reply->type;
        }
    }
    return 0;
}


// ======================= STATE MACHINE =======================
static uint64_t seconds_to_us(uint32_t seconds){
    return (uint64_t)seconds * 1000000u;
}


static void dhcp_apply_static(w5500_t *dev){
    memcpy(dev->ip, dhcp.static_ip, 4);
    memcpy(dev->subnet, dhcp.static_subnet, 4);
    memcpy(dev->gateway, dhcp.static_gateway, 4);
    dev->dhcp_bound = false;
    dev->dhcp_lease_s = 0;
    w5500_priv_set_network(dev);
}


static void dhcp_restart(uint64_t delay_us){
    dhcp.state = DHCP_STATE_INIT;
    dhcp.t_retry = time_us_64() + delay_us;
}


static void dhcp_bind(w5500_t *dev, const dhcp_reply_t *reply){
    uint64_t now = time_us_64();
    memcpy(dev->ip, reply->yiaddr, 4);
    if(reply->has_subnet){
        memcpy(dev->subnet, reply->subnet, 4);
    }
    memcpy(dev->gateway, reply->has_router ? reply->router : ip_zero, 4);
    if(reply->server[0] || reply->server[1] || reply->server[2] || reply->server[3]){
        memcpy(dhcp.server, reply->server, 4);
    }
    w5500_priv_set_network(dev);

    uint32_t lease = (reply->lease_s == 0) ? 3600 : reply->lease_s;
    dev->dhcp_lease_s = lease;
    dev->dhcp_bound = true;
    dhcp.state = DHCP_STATE_BOUND;
    dhcp.attempts = 0;
    dhcp.t_fallback = 0;
    if(lease == 0xFFFFFFFFu){
        // infinite lease: no renewal
        dhcp.t_renew = dhcp.t_rebind = dhcp.t_expire = UINT64_MAX;
    } else {
        dhcp.t_renew = now + seconds_to_us(reply->has_t1 ? reply->t1_s : lease / 2);
        dhcp.t_rebind = now + seconds_to_us(reply->has_t2 ? reply->t2_s : lease / 8 * 7);
        dhcp.t_expire = now + seconds_to_us(lease);
    }
}


static void dhcp_new_xid(w5500_t *dev){
    uint64_t now = time_us_64();
    dhcp.xid = (uint32_t)now ^ ((uint32_t)dev->mac[2] << 24 | (uint32_t)dev->mac[3] << 16 |
                                     (uint32_t)dev->mac[4] << 8 | dev->mac[5]) ^ (uint32_t)(now >> 32);
}


void w5500_priv_dhcp_prepare(w5500_t *dev){
    // The configured values are the fallback (saved only once, a later init keeps them)
    if(!dhcp.prepared){
        memcpy(dhcp.static_ip, dev->ip, 4);
        memcpy(dhcp.static_subnet, dev->subnet, 4);
        memcpy(dhcp.static_gateway, dev->gateway, 4);
        dhcp.prepared = true;
    }
    memset(dev->ip, 0, 4);
    memset(dev->gateway, 0, 4);
    memcpy(dev->subnet, dhcp.static_subnet, 4);
    dhcp.state = DHCP_STATE_INIT;
    dhcp.attempts = 0;
    dhcp.t_retry = 0;
    dhcp.t_check = 0;
    dhcp.link_last = false;
}


void w5500_priv_dhcp_step(w5500_t *dev){
    uint64_t now = time_us_64();
    dhcp_reply_t reply;

    // New link (other cable or network): start again, without answer the configured values are used
    if(dev->link_up && !dhcp.link_last){
        dhcp.t_fallback = now + 1000u * W5500_DHCP_TIMEOUT_MS;
        dhcp.attempts = 0;
        dev->dhcp_bound = false;    // the address stays until a new lease or the fallback
        if(dhcp.state != DHCP_STATE_SELECTING && dhcp.state != DHCP_STATE_REQUESTING){
            dhcp_restart(0);
        }
    }
    dhcp.link_last = dev->link_up;
    if(!dev->link_up){
        return;
    }

    switch(dhcp.state){
        case DHCP_STATE_INIT:
            if(now >= dhcp.t_retry){
                sock_flush(dev);
                dhcp_new_xid(dev);
                dhcp_send(dev, DHCP_MSG_DISCOVER, false, ip_broadcast);
                dhcp.state = DHCP_STATE_SELECTING;
                dhcp.t_retry = now + DHCP_REPLY_TIMEOUT_US;
            }
            break;

        case DHCP_STATE_SELECTING:
        case DHCP_STATE_REQUESTING:
            if(now >= dhcp.t_check){
                dhcp.t_check = now + DHCP_CHECK_US;
                uint8_t type = dhcp_receive(dev, &reply);
                if(dhcp.state == DHCP_STATE_SELECTING && type == DHCP_MSG_OFFER){
                    memcpy(dhcp.offer_ip, reply.yiaddr, 4);
                    memcpy(dhcp.server, reply.server, 4);
                    dhcp_send(dev, DHCP_MSG_REQUEST, false, ip_broadcast);
                    dhcp.state = DHCP_STATE_REQUESTING;
                    dhcp.t_retry = now + DHCP_REPLY_TIMEOUT_US;
                    break;
                }
                if(dhcp.state == DHCP_STATE_REQUESTING && type == DHCP_MSG_ACK){
                    dhcp_bind(dev, &reply);
                    break;
                }
                if(type == DHCP_MSG_NAK){
                    dhcp_restart(0);
                    break;
                }
            }
            if(now >= dhcp.t_retry){
                // No answer: some quick attempts, then less often
                dhcp.attempts++;
                dhcp_restart((dhcp.attempts < DHCP_QUICK_ATTEMPTS) ? 0 : DHCP_RETRY_US);
            }
            break;

        case DHCP_STATE_BOUND:
            if(now >= dhcp.t_renew){
                sock_flush(dev);
                dhcp_new_xid(dev);
                dhcp_send(dev, DHCP_MSG_REQUEST, true, dhcp.server);
                dhcp.state = DHCP_STATE_RENEWING;
                dhcp.t_retry = now + DHCP_RENEW_RETRY_US;
            }
            break;

        case DHCP_STATE_RENEWING:
            if(now >= dhcp.t_check){
                dhcp.t_check = now + DHCP_CHECK_US;
                uint8_t type = dhcp_receive(dev, &reply);
                if(type == DHCP_MSG_ACK){
                    dhcp_bind(dev, &reply);
                    break;
                }
                if(type == DHCP_MSG_NAK){
                    // The address is not valid any more: new lease (until then, the old address stays)
                    dev->dhcp_bound = false;
                    dhcp.t_fallback = now + 1000u * W5500_DHCP_TIMEOUT_MS;
                    dhcp_restart(0);
                    break;
                }
            }
            if(now >= dhcp.t_expire){
                dev->dhcp_bound = false;
                dhcp.t_fallback = now + 1000u * W5500_DHCP_TIMEOUT_MS;
                dhcp_restart(0);
            } else if(now >= dhcp.t_retry){
                // Renewal at the server of the lease, after T2 at any server (broadcast)
                dhcp_send(dev, DHCP_MSG_REQUEST, true, (now >= dhcp.t_rebind) ? ip_broadcast : dhcp.server);
                dhcp.t_retry = now + DHCP_RENEW_RETRY_US;
            }
            break;

        default:
            dhcp_restart(0);
            break;
    }

    // Without lease after the waiting time: configured values (the client keeps trying in the background)
    if(!dev->dhcp_bound && dhcp.t_fallback != 0 && now >= dhcp.t_fallback){
        dhcp.t_fallback = 0;
        if(memcmp(dev->ip, dhcp.static_ip, 4) != 0){
            dhcp_apply_static(dev);
        }
    }
}


bool w5500_priv_dhcp_start(w5500_t *dev){
    uint64_t t_end = time_us_64() + 1000u * W5500_DHCP_TIMEOUT_MS;
    sock_open(dev);
    while(!dev->dhcp_bound && time_us_64() < t_end){
        w5500_priv_update_link(dev);
        w5500_priv_dhcp_step(dev);
        sleep_ms(1);
    }
    if(!dev->dhcp_bound){
        dhcp_apply_static(dev);
        dhcp.t_fallback = 0;
    }
    return dev->dhcp_bound;
}
