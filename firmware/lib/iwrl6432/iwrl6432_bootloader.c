/* IWRL6432 ROM UART bootloader client. See iwrl6432_bootloader.h. */
#include <string.h>
#include <stdbool.h>

#include "iwrl6432_bootloader.h"

#define BL_SYNC                 0xAAU
#define BL_ACK                  0xCCU
#define BL_NACK                 0x33U
#define BL_OP_PING              0x20U
#define BL_OP_START_DOWNLOAD    0x21U
#define BL_OP_FILE_CLOSE        0x22U
#define BL_OP_SEND_DATA         0x24U

#define BL_STORAGE_SFLASH       2U
#define BL_FILE_META_IMAGE1     4U

static void put_be32(uint8_t *out, uint32_t value)
{
	out[0] = (uint8_t)(value >> 24);
	out[1] = (uint8_t)(value >> 16);
	out[2] = (uint8_t)(value >> 8);
	out[3] = (uint8_t)value;
}

static int send_packet(const struct iwrl_port *port, const uint8_t *payload, size_t len)
{
	uint8_t header[4];
	uint8_t checksum = 0U;
	size_t i;
	int rc;

	for (i = 0U; i < len; i++) {
		checksum = (uint8_t)(checksum + payload[i]);
	}
	header[0] = BL_SYNC;
	header[1] = (uint8_t)((len + 2U) >> 8);
	header[2] = (uint8_t)(len + 2U);
	header[3] = checksum;

	rc = port->write(port->ctx, header, sizeof(header));
	if (rc != 0) return rc < 0 ? rc : IWRL_ERR_ARGUMENT;
 rc=port->write(port->ctx,payload,len);
 return rc<=0?rc:IWRL_ERR_ARGUMENT;
}

static int read_exact(const struct iwrl_port *port, uint8_t *data, size_t len,
		      uint32_t timeout_ms)
{
	size_t got = 0U;

	while (got < len) {
		int rc = port->read(port->ctx, &data[got], len - got, timeout_ms);

		if (rc < 0) {
			return rc;
		}
		if (rc == 0) {
			return IWRL_ERR_TIMEOUT;
		}
		got += (size_t)rc;
	}
	return IWRL_OK;
}

/* TI SWRU599C section4.6.3: 0004, checksum, 00, status. */
static int read_ack(const struct iwrl_port *port,uint32_t timeout_ms)
{
 uint8_t frame[5];int rc=read_exact(port,frame,sizeof(frame),timeout_ms);
 if(rc)return rc;
 if(frame[0] || frame[1]!=4 || frame[3] || frame[2]!=frame[4])return IWRL_ERR_NACK;
 return frame[4]==BL_ACK?0:frame[4]==BL_NACK?IWRL_ERR_NACK:IWRL_ERR_NACK;
}

static int command(const struct iwrl_port *port, const uint8_t *payload, size_t len,
		   uint32_t timeout_ms)
{
	int rc = send_packet(port, payload, len);

	if (rc < 0) {
		return rc;
	}
	return read_ack(port, timeout_ms);
}

void iwrl_bl_default_timeouts(struct iwrl_bl_timeouts *t)
{
	t->connect_ms = 300U;
	t->erase_ms = 20000U;
	t->chunk_ms = 5000U;
}

int iwrl_bl_connect(const struct iwrl_port *port, const struct iwrl_bl_timeouts *t,
		    unsigned int attempts)
{
	static const uint8_t ping[] = { BL_OP_PING };
 if(!port || !port->write || !port->read || !port->flush_rx || !t || !attempts)return IWRL_ERR_ARGUMENT;
	int rc = IWRL_ERR_TIMEOUT;
	unsigned int attempt;

	for (attempt = 0U; attempt < attempts; attempt++) {
		port->flush_rx(port->ctx);
		rc = command(port, ping, sizeof(ping), t->connect_ms);
		if (rc == IWRL_OK) {
			break;
		}
	}
	return rc;
}


int iwrl_bl_begin(const struct iwrl_port *port,const struct iwrl_bl_timeouts *t,size_t size,struct iwrl_bl_stream *s)
{
 uint8_t packet[17];
 if(!port || !t || !s || !size || size>=IWRL_BL_MAX_IMAGE_SIZE)return IWRL_ERR_ARGUMENT;
 *s=(struct iwrl_bl_stream){.size=size,.failed=1};
 packet[0]=BL_OP_START_DOWNLOAD;put_be32(packet+1,(uint32_t)size);
 put_be32(packet+5,BL_STORAGE_SFLASH);put_be32(packet+9,BL_FILE_META_IMAGE1);put_be32(packet+13,0);
 port->flush_rx(port->ctx);int rc=command(port,packet,sizeof(packet),t->erase_ms);
 if(!rc)s->failed=0;return rc;
}
int iwrl_bl_write(const struct iwrl_port *port,const struct iwrl_bl_timeouts *t,struct iwrl_bl_stream *s,const uint8_t *data,size_t len)
{
 uint8_t packet[1+IWRL_BL_CHUNK_SIZE];
 if(!port || !t || !s || s->failed || s->sent>s->size || !data || !len || len>s->size-s->sent)return IWRL_ERR_ARGUMENT;
 while(len) {
  size_t n=len>IWRL_BL_CHUNK_SIZE?IWRL_BL_CHUNK_SIZE:len;
  packet[0]=BL_OP_SEND_DATA;memcpy(packet+1,data,n);
  int rc=command(port,packet,n+1,t->chunk_ms);
  if(rc) {s->failed=1;return rc;}
  s->sent+=n;data+=n;len-=n;
 }
 return 0;
}
int iwrl_bl_finish(const struct iwrl_port *port,const struct iwrl_bl_timeouts *t,struct iwrl_bl_stream *s)
{
 uint8_t packet[5]={BL_OP_FILE_CLOSE};
 if(!port || !t || !s || s->failed || s->sent!=s->size)return IWRL_ERR_ARGUMENT;
 put_be32(packet+1,BL_STORAGE_SFLASH);s->failed=1;
 int rc=command(port,packet,sizeof(packet),t->erase_ms);if(rc)return rc;
 const uint8_t query=0x23;uint8_t response[11];
 rc=send_packet(port,&query,1);if(rc)return rc;
 rc=read_exact(port,response,sizeof(response),t->erase_ms);if(rc)return rc;
 if(response[0] || response[1]!=10)return IWRL_ERR_NACK;
 uint8_t sum=0;bool error=false;
 for(unsigned i=3;i<sizeof(response);++i) {sum=(uint8_t)(sum+response[i]);if(response[i])error=true;}
 return sum!=response[2] || error?IWRL_ERR_NACK:0;
}
int iwrl_bl_download(const struct iwrl_port *port,const struct iwrl_bl_timeouts *t,const uint8_t *image,size_t len,iwrl_bl_progress_fn progress,void *user)
{
 if(!image)return IWRL_ERR_ARGUMENT;
 struct iwrl_bl_stream s;int rc=iwrl_bl_begin(port,t,len,&s);if(rc)return rc;
 while(s.sent<len) {
  size_t n=len-s.sent;if(n>IWRL_BL_CHUNK_SIZE)n=IWRL_BL_CHUNK_SIZE;
  rc=iwrl_bl_write(port,t,&s,image+s.sent,n);if(rc)return rc;
  if(progress)progress(s.sent,len,user);
 }
 return iwrl_bl_finish(port,t,&s);
}
