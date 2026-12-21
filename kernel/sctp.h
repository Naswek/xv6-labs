#include "types.h"

struct sctp_header {
  uint16 source_port;
  uint16 destination_port;
  uint32 verification_tag;
  uint32 checksum;
};

struct chunk {
  uint8 type;
  uint8 flags;
  uint16 length;
};

struct data_chunk {
  struct chunk chunk_header;
  uint32 tsn;
  uint16 stream_id;
  uint16 stream_seq_num;
  uint32 ppid;
  uint8 user_data[];
};

struct sctp_init {
  struct chunk chunk_header;
  uint32 init_tag;
  uint32 a_rwnd;
  uint16 out_streams;
  uint16 in_streams;
  uint32 init_tsn;
};

struct sctp_cookie_echo {
  struct chunk chunk_header;
  uint8 cookie[];
};

struct select_ack {
  struct chunk chunk_header;
  uint32 cumulative_tsn_ack;
  uint32 a_rwnd;
  uint16 num_of_gap_ack;
  uint16 num_of_dupls_tsn;
};

#define SCTP_PROTO             132
#define SCTP_DATA              0
#define SCTP_INIT              1
#define SCTP_INIT_ACK          2
#define SCTP_SACK              3
#define SCTP_COOKIE_ECHO       10
#define SCTP_COOKIE_ACK        11
#define SCTP_PARAM_STATE_COOKIE 7
#define SCTP_DATA_FLAG_E       0x01
#define SCTP_DATA_FLAG_B       0x02

enum sctp_state {
  SCTP_CLOSED, 
  SCTP_COOKIE_WAIT,
  SCTP_COOKIE_ECHOED,
  SCTP_ESTABLISHED
};


struct sctp_association {
  enum sctp_state state;
  uint32 peer_ip;
  uint16 local_port;
  uint16 peer_port;
  uint32 local_tag;
  uint32 peer_tag;
  uint32 next_tsn;
  uint32 recv_tsn;
  uint32 acked_tsn;
  uint16 send_ssn;
  uint16 recv_ssn;
  uint32 peer_rwnd;
};

struct sctp_param {
  uint16 type;
  uint16 length;
};

struct sctp_cookie {
  uint32 peer_ip;
  uint16 local_port;
  uint16 peer_port;
  uint32 local_tag;
  uint32 peer_tag;
  uint32 local_initial_tsn;
  uint32 peer_initial_tsn;
  uint32 peer_rwnd;
};


struct sctp_init_ack {
  struct sctp_init init;
  struct sctp_param param;
  struct sctp_cookie cookie;
};