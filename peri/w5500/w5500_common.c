#include "peri/w5500/w5500_internal.h"
#include "hardware/gpio.h"
#include "hardware/spi.h"
#include <string.h>


// ======================= INTERNAL FUNCS =======================
static void w5500_frame(w5500_t *dev, uint8_t block, uint16_t address, bool write, const uint8_t *data_tx, uint8_t *data_rx, size_t length){
    uint8_t header[3] = {(uint8_t)(address >> 8), (uint8_t)address, (uint8_t)((block << 3) | (write ? 0x04 : 0x00))};
    gpio_put(dev->gpio_csn, false);
    spi_write_blocking(dev->spi->spi_mod, header, 3);
    if(write){
        spi_write_blocking(dev->spi->spi_mod, data_tx, length);
    } else {
        spi_read_blocking(dev->spi->spi_mod, 0x00, data_rx, length);
    }
    gpio_put(dev->gpio_csn, true);
}


static uint8_t w5500_read8(w5500_t *dev, uint8_t block, uint16_t address){
    uint8_t data = 0;
    w5500_priv_read(dev, block, address, &data, 1);
    return data;
}


static void w5500_write8(w5500_t *dev, uint8_t block, uint16_t address, uint8_t value){
    w5500_priv_write(dev, block, address, &value, 1);
}


/* The 16 bit counters can change during reading, they are read until two values are equal (datasheet) */
static uint16_t w5500_read16_stable(w5500_t *dev, uint16_t address){
    uint16_t value = w5500_priv_sreg_read16(dev, address);
    for(uint8_t idx = 0; idx < 10; idx++){
        uint16_t check = w5500_priv_sreg_read16(dev, address);
        if(check == value){
            break;
        }
        value = check;
    }
    return value;
}


static void w5500_reset(w5500_t *dev){
    if(dev->gpio_rstn != W5500_GPIO_UNUSED){
        gpio_put(dev->gpio_rstn, false);
        sleep_ms(1);
        gpio_put(dev->gpio_rstn, true);
        sleep_ms(50);
    } else {
        w5500_write8(dev, W5500_BLOCK_COMMON, W5500_MR, 0x80);
        uint64_t t_end = time_us_64() + 100000;
        while((w5500_read8(dev, W5500_BLOCK_COMMON, W5500_MR) & 0x80) && time_us_64() < t_end){
            sleep_us(100);
        }
    }
}


/* Gives the buffer memory to the used socket (packet_size), with DHCP socket 1 gets 2 kB, with discovery socket 2 gets 1 kB,
   the other sockets get none */
static bool w5500_set_buffers(w5500_t *dev){
    bool use_discovery = dev->discovery_port != 0 && dev->discovery_answer != NULL;
    uint16_t size_max = (dev->use_dhcp || use_discovery) ? W5500_PACKET_SIZE_DHCP_MAX : W5500_PACKET_SIZE_MAX;
    if(dev->packet_size == 0 || dev->packet_size > size_max){
        dev->packet_size = size_max;
    }
    uint16_t size_kb = dev->packet_size / 1024;
    if(dev->packet_size % 1024 != 0 || size_kb == 0 || size_kb > W5500_PACKET_SIZE_MAX / 1024 || (size_kb & (size_kb - 1)) != 0){
        return false;
    }
    bool ok = true;
    for(uint8_t sock = 0; sock < W5500_NUM_SOCKETS; sock++){
        uint8_t block = (uint8_t)(1 + 4 * sock);
        uint8_t value = 0;
        if(sock == W5500_SOCKET){
            value = (uint8_t)size_kb;
        } else if(sock == 1 && dev->use_dhcp){
            value = 2;
        } else if(sock == 2 && use_discovery){
            value = 1;
        }
        w5500_write8(dev, block, W5500_Sn_RXBUF_SIZE, value);
        w5500_write8(dev, block, W5500_Sn_TXBUF_SIZE, value);
        ok &= w5500_read8(dev, block, W5500_Sn_RXBUF_SIZE) == value && w5500_read8(dev, block, W5500_Sn_TXBUF_SIZE) == value;
    }
    return ok;
}


// ======================= INTERNAL FUNCS (SHARED) =======================
/* Writes gateway, subnet, MAC and IP (consecutive registers) and checks them */
bool w5500_priv_set_network(w5500_t *dev){
    uint8_t data[18], check[18];
    memcpy(data, dev->gateway, 4);
    memcpy(data + 4, dev->subnet, 4);
    memcpy(data + 8, dev->mac, 6);
    memcpy(data + 14, dev->ip, 4);
    w5500_priv_write(dev, W5500_BLOCK_COMMON, W5500_GAR, data, sizeof(data));
    w5500_priv_read(dev, W5500_BLOCK_COMMON, W5500_GAR, check, sizeof(check));
    return memcmp(data, check, sizeof(data)) == 0;
}


void w5500_priv_read(w5500_t *dev, uint8_t block, uint16_t address, uint8_t *data, size_t length){
    w5500_frame(dev, block, address, false, NULL, data, length);
}


void w5500_priv_write(w5500_t *dev, uint8_t block, uint16_t address, const uint8_t *data, size_t length){
    w5500_frame(dev, block, address, true, data, NULL, length);
}


uint8_t w5500_priv_sreg_read8(w5500_t *dev, uint16_t address){
    return w5500_read8(dev, W5500_BLOCK_SREG, address);
}


void w5500_priv_sreg_write8(w5500_t *dev, uint16_t address, uint8_t value){
    w5500_write8(dev, W5500_BLOCK_SREG, address, value);
}


uint16_t w5500_priv_sreg_read16(w5500_t *dev, uint16_t address){
    uint8_t data[2] = {0};
    w5500_priv_read(dev, W5500_BLOCK_SREG, address, data, 2);
    return (uint16_t)((data[0] << 8) | data[1]);
}


void w5500_priv_sreg_write16(w5500_t *dev, uint16_t address, uint16_t value){
    uint8_t data[2] = {(uint8_t)(value >> 8), (uint8_t)value};
    w5500_priv_write(dev, W5500_BLOCK_SREG, address, data, 2);
}


bool w5500_priv_init(w5500_t *dev, uint8_t protocol, uint8_t state_expected){
    dev->init_done = false;
    dev->connected = false;
    memset(dev->remote_ip, 0, sizeof(dev->remote_ip));
    dev->remote_port = 0;
    if(!dev->spi->init_done){
        configure_spi_module(dev->spi, false);
    }

    gpio_init(dev->gpio_csn);
    gpio_set_dir(dev->gpio_csn, GPIO_OUT);
    gpio_put(dev->gpio_csn, true);
    if(dev->gpio_rstn != W5500_GPIO_UNUSED){
        gpio_init(dev->gpio_rstn);
        gpio_set_dir(dev->gpio_rstn, GPIO_OUT);
        gpio_put(dev->gpio_rstn, true);
    }
    if(dev->gpio_intn != W5500_GPIO_UNUSED){
        gpio_init(dev->gpio_intn);
        gpio_set_dir(dev->gpio_intn, GPIO_IN);
        gpio_pull_up(dev->gpio_intn);
    }

    w5500_reset(dev);
    dev->dhcp_bound = false;
    dev->dhcp_lease_s = 0;
    if(dev->use_dhcp){
        w5500_priv_dhcp_prepare(dev);
    }
    if(w5500_get_version(dev) != W5500_VERSION || !w5500_set_buffers(dev) || !w5500_priv_set_network(dev)){
        return false;
    }
    // INTn: interrupts of the used socket for new data (RECV) and, with TCP, for a closed connection (DISCON, TIMEOUT)
    bool use_intn = dev->gpio_intn != W5500_GPIO_UNUSED;
    uint8_t mask = (protocol == W5500_Sn_MR_TCP) ? (W5500_IR_RECV | W5500_IR_DISCON | W5500_IR_TIMEOUT) : W5500_IR_RECV;
    w5500_priv_sreg_write8(dev, W5500_Sn_IMR, use_intn ? mask : 0x00);
    w5500_write8(dev, W5500_BLOCK_COMMON, W5500_SIMR, use_intn ? (uint8_t)(1u << W5500_SOCKET) : 0x00);
    dev->rx_pending = false;

    w5500_priv_update_link(dev);
    if(dev->use_dhcp){
        w5500_priv_dhcp_start(dev);
    }
    dev->init_done = w5500_priv_open(dev, protocol, state_expected);
    return dev->init_done;
}


void w5500_priv_maintain(w5500_t *dev){
    w5500_priv_update_link(dev);
    if(dev->use_dhcp){
        w5500_priv_dhcp_step(dev);
    }
    if(dev->discovery_port != 0 && dev->discovery_answer != NULL){
        w5500_priv_discovery_step(dev);
    }
}


bool w5500_priv_rx_check(w5500_t *dev){
    if(dev->gpio_intn == W5500_GPIO_UNUSED){
        return true;
    }
    if(gpio_get(dev->gpio_intn) && !dev->rx_pending){
        return false;
    }
    w5500_priv_sreg_write8(dev, W5500_Sn_IR, W5500_IR_RECV);
    return true;
}


void w5500_priv_update_link(w5500_t *dev){
    uint8_t phy = w5500_read8(dev, W5500_BLOCK_COMMON, W5500_PHYCFGR);
    dev->link_up = (phy & 0x01) != 0;
    dev->speed_100mbit = (phy & 0x02) != 0;
    dev->full_duplex = (phy & 0x04) != 0;
}


uint8_t w5500_priv_status(w5500_t *dev){
    return w5500_priv_sreg_read8(dev, W5500_Sn_SR);
}


bool w5500_priv_command(w5500_t *dev, uint8_t command){
    w5500_priv_sreg_write8(dev, W5500_Sn_CR, command);
    uint64_t t_end = time_us_64() + W5500_TIMEOUT_US;
    while(w5500_priv_sreg_read8(dev, W5500_Sn_CR) != 0){
        if(time_us_64() > t_end){
            return false;
        }
    }
    return true;
}


bool w5500_priv_open(w5500_t *dev, uint8_t protocol, uint8_t state_expected){
    w5500_priv_close(dev);
    w5500_priv_sreg_write8(dev, W5500_Sn_MR, protocol);
    w5500_priv_sreg_write16(dev, W5500_Sn_PORT, dev->port);
    w5500_priv_command(dev, W5500_CMD_OPEN);
    if(w5500_priv_status(dev) != state_expected){
        w5500_priv_close(dev);
        return false;
    }
    return true;
}


void w5500_priv_close(w5500_t *dev){
    w5500_priv_command(dev, W5500_CMD_CLOSE);
    w5500_priv_sreg_write8(dev, W5500_Sn_IR, 0xFF);
}


uint16_t w5500_priv_rx_size(w5500_t *dev){
    return w5500_read16_stable(dev, W5500_Sn_RX_RSR);
}


uint16_t w5500_priv_tx_free(w5500_t *dev){
    return w5500_read16_stable(dev, W5500_Sn_TX_FSR);
}


void w5500_priv_write_tx(w5500_t *dev, const uint8_t *data, uint16_t length){
    // The W5500 maps the 16 bit pointer into the TX buffer of the socket, no wrap-around is needed
    uint16_t ptr = w5500_priv_sreg_read16(dev, W5500_Sn_TX_WR);
    w5500_priv_write(dev, W5500_BLOCK_TX, ptr, data, length);
    w5500_priv_sreg_write16(dev, W5500_Sn_TX_WR, (uint16_t)(ptr + length));
}


bool w5500_priv_send_and_wait(w5500_t *dev){
    if(!w5500_priv_command(dev, W5500_CMD_SEND)){
        return false;
    }
    uint64_t t_end = time_us_64() + W5500_TIMEOUT_US;
    while(true){
        uint8_t ir = w5500_priv_sreg_read8(dev, W5500_Sn_IR);
        if(ir & W5500_IR_SEND_OK){
            w5500_priv_sreg_write8(dev, W5500_Sn_IR, W5500_IR_SEND_OK);
            return true;
        }
        if(ir & W5500_IR_TIMEOUT){
            w5500_priv_sreg_write8(dev, W5500_Sn_IR, W5500_IR_TIMEOUT);
            return false;
        }
        if(w5500_priv_status(dev) == W5500_SOCK_CLOSED || time_us_64() > t_end){
            return false;
        }
    }
}


void w5500_priv_read_rx(w5500_t *dev, uint16_t offset, uint8_t *data, uint16_t length){
    uint16_t ptr = w5500_priv_sreg_read16(dev, W5500_Sn_RX_RD);
    w5500_priv_read(dev, W5500_BLOCK_RX, (uint16_t)(ptr + offset), data, length);
}


void w5500_priv_consume_rx(w5500_t *dev, uint16_t length){
    uint16_t ptr = w5500_priv_sreg_read16(dev, W5500_Sn_RX_RD);
    w5500_priv_sreg_write16(dev, W5500_Sn_RX_RD, (uint16_t)(ptr + length));
    w5500_priv_command(dev, W5500_CMD_RECV);
}


// ======================= CALLABLE FUNCS =======================
uint8_t w5500_get_version(w5500_t *dev){
    return w5500_read8(dev, W5500_BLOCK_COMMON, W5500_VERSIONR);
}
