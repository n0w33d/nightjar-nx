#pragma once
#define MBEDTLS_ALLOW_PRIVATE_ACCESS
#include <mbedtls/aes.h>
#include <mbedtls/sha256.h>
#include <mbedtls/pk.h>
#include <mbedtls/x509_crt.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ctr_drbg.h>
#include <curl/curl.h>
#include <switch.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

enum { NJ_B4=4, NJ_B16=16, NJ_B32=32, NJ_B48=48, NJ_B102=102, NJ_B512=512, NJ_B4096=4096 };

static size_t nj_curl_str(void* p, size_t s, size_t n, void* u){ ((std::string*)u)->append((char*)p, s*n); return s*n; }

static std::string nj_hex_enc(const uint8_t* d, size_t n){
  static const char* lut="0123456789ABCDEF";
  std::string o; o.reserve(n*2);
  for(size_t i=0;i<n;i++){ uint8_t b=*(d+i); o.push_back(*(lut+(b>>4))); o.push_back(*(lut+(b&15))); }
  return o;
}

static std::vector<uint8_t> nj_hex_dec(const std::string& h){
  auto hv=[](char c)->int{ if(c>='0'&&c<='9')return c-'0'; if(c>='a'&&c<='f')return c-'a'+10; if(c>='A'&&c<='F')return c-'A'+10; return 0; };
  std::vector<uint8_t> o; o.reserve(h.size()/2);
  for(size_t i=0;i+1<h.size();i+=2) o.push_back((uint8_t)((hv(*(h.data()+i))<<4)|hv(*(h.data()+i+1))));
  return o;
}

static std::string nj_xml_tag(const std::string& x, const char* tag){
  std::string o=std::string("<")+tag+">", c=std::string("</")+tag+">";
  auto p1=x.find(o), p2=x.find(c);
  return (p1!=std::string::npos && p2!=std::string::npos && p2>p1+o.size()) ? x.substr(p1+o.size(), p2-p1-o.size()) : "";
}

static bool nj_is_remote_ip(const char* ip){
  unsigned int a=0,b=0,c=0,d=0;
  if(sscanf(ip,"%u.%u.%u.%u",&a,&b,&c,&d)!=4) return true;
  return !(a==10 || (a==192 && b==168) || (a==172 && b>=16 && b<=31));
}

static std::string nj_http(const std::string& url, long tout=8, bool mtls=false){
  CURL* c=curl_easy_init(); if(!c) return "";
  std::string out;
  curl_easy_setopt(c, CURLOPT_URL, url.c_str());
  curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L);
  curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 0L);
  curl_easy_setopt(c, CURLOPT_TIMEOUT, tout);
  if(mtls){
    curl_easy_setopt(c, CURLOPT_SSLCERT, "sdmc:/switch/nightjar/client.pem");
    curl_easy_setopt(c, CURLOPT_SSLKEY, "sdmc:/switch/nightjar/key.pem");
  }
  curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, nj_curl_str);
  curl_easy_setopt(c, CURLOPT_WRITEDATA, &out);
  curl_easy_perform(c); curl_easy_cleanup(c);
  return out;
}

static void nj_aes_ecb(const uint8_t* key16, const uint8_t* in, uint8_t* out, size_t len, int mode){
  mbedtls_aes_context ctx; mbedtls_aes_init(&ctx);
  if(mode==MBEDTLS_AES_ENCRYPT) mbedtls_aes_setkey_enc(&ctx, key16, 128);
  else mbedtls_aes_setkey_dec(&ctx, key16, 128);
  for(size_t off=0; off<len; off+=16) mbedtls_aes_crypt_ecb(&ctx, mode, in+off, out+off);
  mbedtls_aes_free(&ctx);
}

static std::string nj_pair_rubylight(const char* host, const char* pin4){
  FILE* cf=fopen("sdmc:/switch/nightjar/client.pem","rb");
  if(!cf) return "Missing client.pem";
  char pem_buf[NJ_B4096]={0}; size_t pem_len=fread(pem_buf,1,NJ_B4096-1,cf); fclose(cf);
  mbedtls_x509_crt crt; mbedtls_x509_crt_init(&crt);
  mbedtls_pk_context pk; mbedtls_pk_init(&pk);
  mbedtls_entropy_context ent; mbedtls_entropy_init(&ent);
  mbedtls_ctr_drbg_context drbg; mbedtls_ctr_drbg_init(&drbg);
  mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &ent, (const unsigned char*)"nj", 2);
  auto clean=[&](){ mbedtls_x509_crt_free(&crt); mbedtls_pk_free(&pk); mbedtls_ctr_drbg_free(&drbg); mbedtls_entropy_free(&ent); };

  if(mbedtls_x509_crt_parse(&crt,(const unsigned char*)pem_buf,pem_len+1)!=0 ||
     mbedtls_pk_parse_keyfile(&pk,"sdmc:/switch/nightjar/key.pem",nullptr)!=0){ clean(); return "Cert parse error"; }

  uint8_t salt[NJ_B16], seed[NJ_B32], skey[NJ_B32], chal[NJ_B16], echal[NJ_B16], csec[NJ_B16];
  csrngGetRandomBytes(salt,NJ_B16); csrngGetRandomBytes(chal,NJ_B16); csrngGetRandomBytes(csec,NJ_B16);
  memcpy(seed,salt,NJ_B16); memcpy(seed+NJ_B16,pin4,NJ_B4); mbedtls_sha256(seed,20,skey,0);

  std::string base=std::string("http://")+host+":47989/pair?uniqueid=0123456789ABCDEF&devicename=NightjarSwitch&updateState=1";
  std::string r1=nj_http(base+"&phrase=getservercert&salt="+nj_hex_enc(salt,NJ_B16)+"&clientcert="+nj_hex_enc((const uint8_t*)pem_buf,pem_len),45,false);
  if(nj_xml_tag(r1,"paired")!="1"){ clean(); return "Timeout/rejected — enter PIN in Rubylight (:47990)"; }

  nj_aes_ecb(skey,chal,echal,NJ_B16,MBEDTLS_AES_ENCRYPT);
  std::string r2=nj_http(base+"&clientchallenge="+nj_hex_enc(echal,NJ_B16),10,false);
  auto cr=nj_hex_dec(nj_xml_tag(r2,"challengeresponse"));
  if(nj_xml_tag(r2,"paired")!="1"||cr.size()<NJ_B48){ clean(); return "Challenge failed (wrong PIN?)"; }
  uint8_t dresp[NJ_B48]={0}; nj_aes_ecb(skey,cr.data(),dresp,NJ_B48,MBEDTLS_AES_DECRYPT);

  std::vector<uint8_t> s3(dresp+NJ_B32,dresp+NJ_B48);
  s3.insert(s3.end(),crt.sig.p,crt.sig.p+crt.sig.len); s3.insert(s3.end(),csec,csec+NJ_B16);
  uint8_t s3h[NJ_B32], s3e[NJ_B32]; mbedtls_sha256(s3.data(),s3.size(),s3h,0);
  nj_aes_ecb(skey,s3h,s3e,NJ_B32,MBEDTLS_AES_ENCRYPT);
  if(nj_xml_tag(nj_http(base+"&serverchallengeresp="+nj_hex_enc(s3e,NJ_B32),10,false),"paired")!="1"){ clean(); return "Server resp rejected"; }

  uint8_t chash[NJ_B32], sig[NJ_B512]; size_t slen=0; mbedtls_sha256(csec,NJ_B16,chash,0);
  mbedtls_pk_sign(&pk,MBEDTLS_MD_SHA256,chash,NJ_B32,sig,&slen,mbedtls_ctr_drbg_random,&drbg);
  std::vector<uint8_t> s4(csec,csec+NJ_B16); s4.insert(s4.end(),sig,sig+slen);
  std::string r4=nj_http(base+"&clientpairingsecret="+nj_hex_enc(s4.data(),s4.size()),10,false);
  std::string r5=nj_http(std::string("https://")+host+":47984/pair?uniqueid=0123456789ABCDEF&devicename=NightjarSwitch&updateState=1&phrase=pairchallenge",10,true);
  clean();
  return (nj_xml_tag(r4,"paired")=="1"&&nj_xml_tag(r5,"paired")=="1") ? std::string("Paired with ")+host+"!" : "mTLS verify failed";
}

static void nj_rubylight_set_bitrate(const char* host, int kbps){
  nj_http(std::string("https://")+host+":47984/reconfigure?uniqueid=0123456789ABCDEF&bitrate="+std::to_string(kbps),1,true);
}
// === END OF RUBYLIGHT_PAIR.HPP ===
