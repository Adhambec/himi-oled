/* This board's bam-dmux exports zero RX/TX bytes in /proc/net/dev.
 * Read two hardware-independent IP byte totals, without packet capture.
 * A fresh netlink socket keeps a failed request from poisoning later queries. */
#pragma once
#include <linux/netlink.h>
#include <linux/netfilter/nfnetlink.h>
#include <linux/netfilter/nf_tables.h>
#include <endian.h>
#include <sys/socket.h>
#include <sys/time.h>
#define METER_NAME "himi_oled_panel"
static const struct nlattr *meter_attr(const void *data,size_t n,unsigned type){
    const unsigned char *p=data;
    while(n>=sizeof(struct nlattr)){
        const struct nlattr *a=(const void *)p;
        if(a->nla_len<sizeof *a || a->nla_len>n)return NULL;
        if((a->nla_type&NLA_TYPE_MASK)==type)return a;
        size_t step=NLA_ALIGN(a->nla_len);
        if(step>n)return NULL;
        n-=step;p+=step;
    }
    return NULL;
}
static int decode_meter(const struct nlmsghdr *hdr,size_t n,uint32_t seq,uint64_t *bytes){
    size_t overhead=NLMSG_LENGTH(sizeof(struct nfgenmsg));
    if(n<overhead || hdr->nlmsg_len>n || hdr->nlmsg_len<overhead || hdr->nlmsg_seq!=seq ||
       hdr->nlmsg_type!=((NFNL_SUBSYS_NFTABLES<<8)|NFT_MSG_NEWOBJ))return 0;
    const struct nlattr *d=meter_attr((const unsigned char *)hdr+overhead,
                                       hdr->nlmsg_len-overhead,NFTA_OBJ_DATA);
    if(!d)return 0;
    const struct nlattr *a=meter_attr(d+1,d->nla_len-sizeof *d,NFTA_COUNTER_BYTES);
    if(!a || a->nla_len!=sizeof *a+8)return 0;
    uint64_t tmp;memcpy(&tmp,a+1,sizeof tmp);
    *bytes=be64toh(tmp);return 1;
}
static int read_meter(int fd,const char *name,uint32_t seq,uint64_t *bytes){
    struct request {
        struct nlmsghdr header;
        struct nfgenmsg gen;
        unsigned char attrs[96];
    } msg={.header={.nlmsg_type=(NFNL_SUBSYS_NFTABLES<<8)|NFT_MSG_GETOBJ,
                    .nlmsg_seq=seq,.nlmsg_flags=NLM_F_REQUEST},
           .gen={.nfgen_family=1,.version=NFNETLINK_V0}}; /* NFPROTO_INET */
    uint32_t kind=htonl(NFT_OBJECT_COUNTER);
    const struct { unsigned type;const void *ptr;size_t len; } fields[]={
        {NFTA_OBJ_TABLE,METER_NAME,sizeof METER_NAME},
        {NFTA_OBJ_NAME,name,strlen(name)+1},{NFTA_OBJ_TYPE,&kind,sizeof kind}};
    size_t used=0;
    for(unsigned i=0;i<3;i++){
        size_t len=sizeof(struct nlattr)+fields[i].len;
        if(used+NLA_ALIGN(len)>sizeof msg.attrs)return 0;
        struct nlattr a={.nla_type=fields[i].type,.nla_len=len};
        memcpy(msg.attrs+used,&a,sizeof a);
        memcpy(msg.attrs+used+sizeof a,fields[i].ptr,fields[i].len);
        used+=NLA_ALIGN(len);
    }
    msg.header.nlmsg_len=NLMSG_LENGTH(sizeof msg.gen+used);
    struct sockaddr_nl addr={.nl_family=AF_NETLINK};
    if(sendto(fd,&msg,msg.header.nlmsg_len,0,(struct sockaddr *)&addr,sizeof addr)<0)return 0;
    union {struct nlmsghdr h;unsigned char buf[768];} reply;
    socklen_t alen=sizeof addr;
    ssize_t got=recvfrom(fd,reply.buf,sizeof reply.buf,0,(struct sockaddr *)&addr,&alen);
    return got>0 && addr.nl_pid==0 && decode_meter(&reply.h,(size_t)got,seq,bytes);
}
static int mobile_meter(uint64_t *rx,uint64_t *tx){
    int fd=socket(AF_NETLINK,SOCK_RAW|SOCK_CLOEXEC,NETLINK_NETFILTER);
    if(fd<0)return 0;
    struct timeval tv={.tv_usec=30000};
    int ok=!setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv) &&
           read_meter(fd,"h_rx",1,rx) && read_meter(fd,"h_tx",2,tx);
    close(fd);return ok;
}
