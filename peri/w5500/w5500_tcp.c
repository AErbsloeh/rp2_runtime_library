#include "peri/w5500/w5500_tcp.h"
#include "peri/w5500/w5500_internal.h"
#include "hardware/gpio.h"
#include <string.h>


// ======================= INTERNAL FUNCS =======================
static bool w5500_tcp_listen(w5500_t *dev){
    memset(dev->remote_ip, 0, sizeof(dev->remote_ip));
    dev->remote_port = 0;
    dev->connected = false;
    dev->rx_pending = false;
    if(!w5500_priv_open(dev, W5500_Sn_MR_TCP, W5500_SOCK_INIT)){
        return false;
    }
    w5500_priv_command(dev, W5500_CMD_LISTEN);
    return w5500_priv_status(dev) == W5500_SOCK_LISTEN;
}


static void w5500_tcp_read_remote(w5500_t *dev){
    w5500_priv_read(dev, W5500_BLOCK_SREG, W5500_Sn_DIPR, dev->remote_ip, 4);
    dev->remote_port = w5500_priv_sreg_read16(dev, W5500_Sn_DPORT);
}


// ======================= CALLABLE FUNCS =======================
bool w5500_tcp_init(w5500_t *dev){
    if(!w5500_priv_init(dev, W5500_Sn_MR_TCP, W5500_SOCK_INIT)){
        return false;
    }
    dev->init_done = w5500_tcp_listen(dev);
    return dev->init_done;
}


bool w5500_tcp_poll(w5500_t *dev){
    if(!dev->init_done){
        dev->connected = false;
        return false;
    }
    w5500_priv_update_link(dev);
    switch(w5500_priv_status(dev)){
        case W5500_SOCK_ESTABLISHED: {
            // New connection: take the address of the client
            uint8_t ir = w5500_priv_sreg_read8(dev, W5500_Sn_IR);
            if((ir & W5500_IR_CON) || dev->remote_port == 0){
                w5500_priv_sreg_write8(dev, W5500_Sn_IR, W5500_IR_CON);
                w5500_tcp_read_remote(dev);
            }
            dev->connected = true;
            break;
        }
        case W5500_SOCK_CLOSE_WAIT:
            // Client has closed the connection: the remaining data can be read first, then the socket is closed
            dev->connected = w5500_priv_rx_size(dev) > 0;
            if(!dev->connected){
                w5500_priv_command(dev, W5500_CMD_DISCON);
            }
            break;
        case W5500_SOCK_CLOSED:
        case W5500_SOCK_INIT:
            w5500_tcp_listen(dev);
            break;
        default:
            dev->connected = false;
            break;
    }
    return dev->connected;
}


int32_t w5500_tcp_send(w5500_t *dev, const uint8_t *data, size_t length){
    size_t sent = 0;
    uint64_t t_end = time_us_64() + W5500_TIMEOUT_US;
    while(sent < length){
        uint8_t status = w5500_priv_status(dev);
        if(status != W5500_SOCK_ESTABLISHED && status != W5500_SOCK_CLOSE_WAIT){
            dev->connected = false;
            return -1;
        }
        uint16_t free = w5500_priv_tx_free(dev);
        if(free == 0){
            if(time_us_64() > t_end){
                return -1;
            }
            continue;
        }
        uint16_t chunk = (length - sent > free) ? free : (uint16_t)(length - sent);
        w5500_priv_write_tx(dev, data + sent, chunk);
        if(!w5500_priv_send_and_wait(dev)){
            w5500_priv_close(dev);
            dev->connected = false;
            return -1;
        }
        sent += chunk;
        t_end = time_us_64() + W5500_TIMEOUT_US;
    }
    return (int32_t)sent;
}


int32_t w5500_tcp_recv(w5500_t *dev, uint8_t *data, size_t max_length){
    if(!w5500_priv_rx_check(dev)){
        // INTn: no new data and the connection is unchanged
        return dev->connected ? 0 : -1;
    }
    uint16_t size = w5500_priv_rx_size(dev);
    dev->rx_pending = false;
    if(size == 0){
        if(w5500_priv_status(dev) == W5500_SOCK_ESTABLISHED){
            return 0;
        }
        dev->connected = false;
        return -1;
    }
    uint16_t length = (size > max_length) ? (uint16_t)max_length : size;
    w5500_priv_read_rx(dev, 0, data, length);
    w5500_priv_consume_rx(dev, length);
    dev->rx_pending = size > length;
    return length;
}


uint16_t w5500_tcp_available(w5500_t *dev){
    if(dev->gpio_intn != W5500_GPIO_UNUSED && gpio_get(dev->gpio_intn) && !dev->rx_pending){
        return 0;
    }
    return w5500_priv_rx_size(dev);
}


void w5500_tcp_disconnect(w5500_t *dev){
    uint8_t status = w5500_priv_status(dev);
    if(status == W5500_SOCK_ESTABLISHED || status == W5500_SOCK_CLOSE_WAIT){
        w5500_priv_command(dev, W5500_CMD_DISCON);
    }
    w5500_tcp_listen(dev);
}
