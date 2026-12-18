/* lwipopts.h — STM32 Studio : LwIP 2.1 sans RTOS (NO_SYS), TCP + DHCP */
#ifndef LWIPOPTS_H
#define LWIPOPTS_H

#define NO_SYS                      1
#define SYS_LIGHTWEIGHT_PROT        0
#define LWIP_NETCONN                0
#define LWIP_SOCKET                 0

#define MEM_ALIGNMENT               4
#define MEM_SIZE                    (24 * 1024)
#define MEMP_NUM_PBUF               16
#define MEMP_NUM_TCP_PCB            16
#define MEMP_NUM_TCP_PCB_LISTEN     2
#define MEMP_NUM_UDP_PCB            4
#define MEMP_NUM_SYS_TIMEOUT        16
#define PBUF_POOL_SIZE              12
#define PBUF_POOL_BUFSIZE           1524

#define LWIP_IPV4                   1
#define LWIP_ICMP                   1
#define LWIP_UDP                    1
#define LWIP_TCP                    1
#define LWIP_DHCP                   1
#define LWIP_DNS                    1      /* radio Internet, heure NTP */
#define DNS_MAX_SERVERS             2
#define LWIP_DHCP_GET_NTP_SRV       0
#define SNTP_SERVER_DNS             1
#define SNTP_UPDATE_DELAY           3600000
#define SNTP_STARTUP_DELAY          0
void clock_set_epoch(unsigned long sec);
#define SNTP_SET_SYSTEM_TIME(sec)   clock_set_epoch((unsigned long)(sec))
#define LWIP_IGMP                   0
#define TCP_TTL                     255
#define TCP_QUEUE_OOSEQ             0
#define TCP_MSS                     1460
#define TCP_SND_BUF                 (6 * TCP_MSS)
#define TCP_SND_QUEUELEN            (4 * TCP_SND_BUF / TCP_MSS)
#define MEMP_NUM_TCP_SEG            TCP_SND_QUEUELEN
#define TCP_WND                     (4 * TCP_MSS)
#define LWIP_TCP_KEEPALIVE          0

#define LWIP_NETIF_LINK_CALLBACK    1
#define LWIP_NETIF_STATUS_CALLBACK  1
#define LWIP_NETIF_HOSTNAME         1
#define LWIP_STATS                  0

/* sommes de contrôle calculées par le MAC Ethernet du STM32F7 */
#define CHECKSUM_GEN_IP             0
#define CHECKSUM_GEN_UDP            0
#define CHECKSUM_GEN_TCP            0
#define CHECKSUM_GEN_ICMP           0
#define CHECKSUM_CHECK_IP           0
#define CHECKSUM_CHECK_UDP          0
#define CHECKSUM_CHECK_TCP          0
#define CHECKSUM_CHECK_ICMP         0

#endif
