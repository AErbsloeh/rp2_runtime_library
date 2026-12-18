#include "peri/w5500/w5500_udp.h"
#include "peri/w5500/w5500_internal.h"


// ======================= CALLABLE FUNCS =======================
bool w5500_udp_init(w5500_t *dev){
    uint8_t remote_ip[4] = {dev->remote_ip[0], dev->remote_ip[1], dev->remote_ip[2], dev->remote_ip[3]};
    uint16_t remote_port = dev->remote_port;
    bool ok = w5500_priv_init(dev, W5500_Sn_MR_UDP, W5500_SOCK_UDP);
    // Keep the destination from the configuration
    for(uint8_t idx = 0; idx < 4; idx++){
        dev->remote_ip[idx] = remote_ip[idx];
    }
    dev->remote_port = remote_port;
    dev->connected = ok && dev->link_up;
    return ok;
}


bool w5500_udp_poll(w5500_t *dev){
    if(!dev->init_done){
        dev->connected = false;
        return false;
    }
    w5500_priv_update_link(dev);
    bool open = w5500_priv_status(dev) == W5500_SOCK_UDP;
    if(!open){
        open = w5500_priv_open(dev, W5500_Sn_MR_UDP, W5500_SOCK_UDP);
        dev->rx_pending = false;
    }
    dev->connected = open && dev->link_up;
    return dev->connected;
}


int32_t w5500_udp_send(w5500_t *dev, const uint8_t *data, size_t length){
    if(length == 0 || length > dev->packet_size || w5500_priv_status(dev) != W5500_SOCK_UDP){
        return -1;
    }
    uint64_t t_end = time_us_64() + W5500_TIMEOUT_US;
    while(w5500_priv_tx_free(dev) < length){
        if(time_us_64() > t_end){
            return -1;
        }
    }
    w5500_priv_write(dev, W5500_BLOCK_SREG, W5500_Sn_DIPR, dev->remote_ip, 4);
    w5500_priv_sreg_write16(dev, W5500_Sn_DPORT, dev->remote_port);
    w5500_priv_write_tx(dev, data, (uint16_t)length);
    return w5500_priv_send_and_wait(dev) ? (int32_t)length : -1;
}


int32_t w5500_udp_recv(w5500_t *dev, uint8_t *data, size_t max_length){
    if(!w5500_priv_rx_check(dev)){
        return dev->init_done ? 0 : -1;
    }
    if(w5500_priv_status(dev) != W5500_SOCK_UDP){
        return -1;
    }
    uint16_t size = w5500_priv_rx_size(dev);
    dev->rx_pending = false;
    if(size < 8){
        return 0;
    }
    // Each datagram starts with a header: IP (4 bytes), port (2 bytes), length (2 bytes)
    uint8_t header[8];
    w5500_priv_read_rx(dev, 0, header, 8);
    uint16_t length = (uint16_t)((header[6] << 8) | header[7]);
    uint16_t length_read = (length > max_length) ? (uint16_t)max_length : length;
    w5500_priv_read_rx(dev, 8, data, length_read);
    w5500_priv_consume_rx(dev, (uint16_t)(8 + length));
    dev->rx_pending = size > 8 + length;     // further datagrams in the buffer

    for(uint8_t idx = 0; idx < 4; idx++){
        dev->remote_ip[idx] = header[idx];
    }
    dev->remote_port = (uint16_t)((header[4] << 8) | header[5]);
    return length_read;
}


void w5500_udp_close(w5500_t *dev){
    w5500_priv_close(dev);
    dev->init_done = false;
    dev->connected = false;
}
