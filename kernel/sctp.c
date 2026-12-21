#include "net.h"
#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "spinlock.h"
#include "defs.h"
#include "sctp.h"

#define SCTP_MAX_ASSOC 16

static struct {
  struct spinlock lock;
  struct sctp_association entries[SCTP_MAX_ASSOC];
} sctp_table;


static struct sctp_association * sctp_alloc(enum sctp_state);
static struct sctp_association * sctp_lookup(uint32, uint16, uint16);
static void sctp_free(struct sctp_association *);
static uint32 sctp_crc32c(const void *data, uint32 len);

static void
sctp_fill_header(struct sctp_header *hdr, uint16 sport, uint16 dport, uint32 tag)
{
  hdr->source_port = htons(sport);
  hdr->destination_port = htons(dport);
  hdr->verification_tag = htonl(tag);
  hdr->checksum = 0;
}

static void
sctp_assoc_init(struct sctp_association *assoc, uint32 peer_ip, uint16 local_port, uint16 peer_port)
{
  assoc->peer_ip = peer_ip;
  assoc->local_port = local_port;
  assoc->peer_port = peer_port;
  assoc->local_tag = random_range(1, 0x7FFFFFFF);
  assoc->next_tsn = random_range(1, 0x7FFFFFFF);
  assoc->acked_tsn = assoc->next_tsn - 1;
}

static void
sctp_fill_init(struct sctp_init *init, uint8 type, uint16 len, uint32 tag, uint32 tsn)
{
  init->chunk_header.type = type;
  init->chunk_header.flags = 0;
  init->chunk_header.length = htons(len);
  init->init_tag = htonl(tag);
  init->init_tsn = htonl(tsn);
  init->a_rwnd = htonl(4096);
  init->out_streams = htons(1);
  init->in_streams = htons(1);
}


static void
sctp_update_peer(struct sctp_association *assoc,const struct sctp_init *init)
{
  assoc->peer_tag = ntohl(init->init_tag);
  assoc->recv_tsn = ntohl(init->init_tsn) - 1;
  assoc->peer_rwnd = ntohl(init->a_rwnd);
}

void
sctpinit() 
{
  initlock(&sctp_table.lock, "sctp_table");
  for (int i = 0; i < SCTP_MAX_ASSOC; i++) {
    sctp_table.entries[i].state = SCTP_CLOSED;
  }
}

static struct sctp_association *
sctp_alloc(enum sctp_state state) 
{
  for (int i = 0; i < SCTP_MAX_ASSOC; i++) {
    struct sctp_association *curr_assoc = &sctp_table.entries[i]; 
    if (curr_assoc->state == SCTP_CLOSED) {
      memset(curr_assoc, 0, sizeof(*curr_assoc));
      curr_assoc->state = state;
      return curr_assoc;
    }
  }
  return 0;
}

static struct sctp_association *
sctp_lookup(uint32 peer_ip, uint16 local_port, uint16 peer_port)
{
  for (int i = 0; i < SCTP_MAX_ASSOC; i++) {
    struct sctp_association *curr_assoc = &sctp_table.entries[i];
    if (curr_assoc->state != SCTP_CLOSED && curr_assoc->peer_ip == peer_ip && curr_assoc->local_port == local_port && curr_assoc->peer_port == peer_port) {
      return curr_assoc;
    }
  }
  return 0;
}

static void
sctp_free(struct sctp_association *assoc)
{
  memset(assoc, 0, sizeof(*assoc));
  assoc->state = SCTP_CLOSED;
}

static uint32
sctp_crc32c(const void *data, uint32 len)
{
  const uint8 *p = data;
  uint32 crc = 0xFFFFFFFFU;
  for (uint32 i = 0; i < len; i++) {
    crc ^= p[i];
    for (int j = 0; j < 8; j++) {
      if (crc & 1)
        crc = (crc >> 1) ^ 0x82F63B78U;
      else
        crc >>= 1;
    }
  }
  return ~crc;
}

static int
sctp_send_packet(uint32 dst, uint16 sport, uint16 dport, uint32 tag, const void *chunk, int len)
{
  if (len < 4 || len > 1468) {
    return -1;
  }
  int padded_len = (len + 3) & ~3;
  int total = sizeof(struct sctp_header) + padded_len;
  char *buf = kalloc();
  if (!buf) {
    return -1;
  }
  
  memset(buf, 0, total);
  struct sctp_header *hdr = (struct sctp_header *)buf;
  sctp_fill_header(hdr, sport, dport, tag);
  memmove(hdr + 1, chunk, len);
  hdr->checksum = sctp_crc32c(buf, total);
  int result = ip_send(dst, buf, total);
  kfree(buf);
  return result;
}

int
sctp_connect(uint32 peer_ip, uint16 local_port, uint16 peer_port)
{
  acquire(&sctp_table.lock);
  if (sctp_lookup(peer_ip, local_port, peer_port)) {
    release(&sctp_table.lock);
    return -1;
  }
  
  struct sctp_association *assoc = sctp_alloc(SCTP_COOKIE_WAIT);
  if (!assoc) {
    release(&sctp_table.lock);
    return -1;
  }
  
  sctp_assoc_init(assoc, peer_ip, local_port, peer_port);
  struct sctp_init init = {0};
  sctp_fill_init(&init, SCTP_INIT, sizeof(init), assoc->local_tag, assoc->next_tsn);
  int result = sctp_send_packet(peer_ip, local_port, peer_port, 0, &init, sizeof(init));
  if (result < 0) {
    sctp_free(assoc);
  }
  
  release(&sctp_table.lock);
  return result;
}

static int
sctp_send_cookie_echo(struct sctp_association *assoc, const void *cookie, int len)
{
  if (len <= 0 || len > 1464)
    return -1;
  
  uint8 *buf = kalloc();
  if (!buf)
    return -1;
  
  int total = sizeof(struct chunk) + len;
  struct sctp_cookie_echo *echo = (struct sctp_cookie_echo *)buf;
  echo->chunk_header.type = SCTP_COOKIE_ECHO;
  echo->chunk_header.flags = 0;
  echo->chunk_header.length = htons(total);
  memmove(echo->cookie, cookie, len);
  return sctp_send_packet(
    assoc->peer_ip,
    assoc->local_port,
    assoc->peer_port,
    assoc->peer_tag,
    buf, total
  );
}



static struct sctp_param *
sctp_find_cookie(struct sctp_init *init, int len)
{
  char *p = (char *)init + sizeof(*init);
  int remaining = len - sizeof(*init);
  while (remaining >= (int)sizeof(struct sctp_param)) {
    struct sctp_param *param = (struct sctp_param *)p;
    int size = ntohs(param->length);

    if (size < sizeof(*param) || size > remaining)
      return 0;

    if (ntohs(param->type) == SCTP_PARAM_STATE_COOKIE)
      return param;

    int step = (size + 3) & ~3;
    p += step;
    remaining -= step;
  }
  return 0;
}



static int
sctp_handle_init_ack(struct sctp_association *assoc, struct sctp_init *init, int len)
{
  if (assoc->state != SCTP_COOKIE_WAIT)
    return -1;

  struct sctp_param *param = sctp_find_cookie(init, len);
  if (!param)
    return -1;
  
  sctp_update_peer(assoc, init);
  int cookie_len = ntohs(param->length) - sizeof(*param);
  if (sctp_send_cookie_echo(assoc, param + 1, cookie_len) < 0)
    return -1;
  
  assoc->state = SCTP_COOKIE_ECHOED;
  return 0;
}

static int
sctp_handle_cookie_ack(struct sctp_association *assoc)
{
  if (assoc->state != SCTP_COOKIE_ECHOED)
    return -1;

  assoc->state = SCTP_ESTABLISHED;
  return 0;
}

static int
sctp_check_crc(char *buf, int len)
{
  struct sctp_header *hdr = (struct sctp_header *)buf;
  uint32 received = hdr->checksum;
  hdr->checksum = 0;
  uint32 calculated = sctp_crc32c(buf, len);
  hdr->checksum = received;
  return received == calculated;
}


static int
sctp_handle_chunk(uint32 src_ip, struct sctp_header *hdr, struct chunk *ch, int len)
{
  uint16 sport = ntohs(hdr->source_port);
  uint16 dport = ntohs(hdr->destination_port);  
  struct sctp_association *assoc = sctp_lookup(src_ip, dport, sport);
  if (!assoc) {
    return -1;
  }
  
  switch (ch->type) {
    case SCTP_INIT_ACK:
      if (len < sizeof(struct sctp_init))
        return -1;
      return sctp_handle_init_ack(assoc, (struct sctp_init *)ch, len);
    case SCTP_COOKIE_ACK:
      return sctp_handle_cookie_ack(assoc);
    default:
      return -1;
  }
}


void
sctp_rx(uint32 src_ip, uint32 dst_ip, char *buf, int len)
{
  if (len < sizeof(struct sctp_header) + sizeof(struct chunk))
    return;

  if (!sctp_check_crc(buf, len))
    return;

  struct sctp_header *hdr = (struct sctp_header *)buf;
  struct chunk *ch = (struct chunk *)(hdr + 1);

  int chunk_len = ntohs(ch->length);

  if (chunk_len < sizeof(*ch) ||
      sizeof(*hdr) + ((chunk_len + 3) & ~3) != len)
    return;

  acquire(&sctp_table.lock);
  sctp_handle_chunk(src_ip, hdr, ch, chunk_len);
  release(&sctp_table.lock);
}

static int
sctp_send_data_chunk(struct sctp_association *assoc,
                     const void *data, int len)
{
  struct data_chunk *ch = kalloc();
  if (!ch)
    return -1;
  int total = sizeof(*ch) + len;
  ch->chunk_header.type = SCTP_DATA;
  ch->chunk_header.flags = SCTP_DATA_FLAG_B | SCTP_DATA_FLAG_E;
  ch->chunk_header.length = htons(total);
  ch->tsn = htonl(assoc->next_tsn);
  ch->stream_id = 0;
  ch->stream_seq_num = htons(assoc->send_ssn);
  ch->ppid = 0;
  memmove(ch->user_data, data, len);
  int result = sctp_send_packet(
    assoc->peer_ip, assoc->local_port,
    assoc->peer_port, assoc->peer_tag,
    ch, total
  );
  if (result == 0) {
    assoc->next_tsn++;
    assoc->send_ssn++;
  }
  
  kfree(ch);
  return result;
}

int
sctp_send_data(uint32 peer_ip, uint16 local_port,
               uint16 peer_port, const void *data, int len)
{
  if (len <= 0 || len > 1452)
    return -1;

  acquire(&sctp_table.lock);
  struct sctp_association *assoc = sctp_lookup(peer_ip, local_port, peer_port);
  if (!assoc || assoc->state != SCTP_ESTABLISHED) {
    release(&sctp_table.lock);
    return -1;
  }

  int result = sctp_send_data_chunk(assoc, data, len);
  release(&sctp_table.lock);
  return result;
}

