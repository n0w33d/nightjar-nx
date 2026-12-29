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

enum { NJ_B4=4, NJ_B6=6, NJ_B16=16, NJ_B32=32, NJ_B48=48, NJ_B64=64, NJ_B102=102, NJ_B512=512, NJ_B4096=4096 };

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

// Auto-detects Tailscale CGNAT (100.64.0.0/10), ZeroTier, or public WAN IPs for 1024-byte VPN-safe MTU!
static bool nj_is_remote_ip(const char* ip){
  unsigned int a=0,b=0,c=0,d=0;
  if(sscanf(ip,"%u.%u.%u.%u",&a,&b,&c,&d)!=4) return true;
  if(a==10 || (a==192 && b==168) || (a==172 && b>=16 && b<=31)) return false;
  return true;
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

// Full 5-Stage Cryptographic Pairing with Rubylight / Sunshine / Apollo (:47989 + :47984)
static std::string nj_pair_rubylight(const char* host, const char* pin4){
  FILE* cf=fopen("sdmc:/switch/nightjar/client.pem","rb");
  if(!cf) return "Missing sdmc:/switch/nightjar/client.pem";
  char pem_buf[NJ_B4096]={0}; size_t pem_len=fread(pem_buf,1,NJ_B4096-1,cf); fclose(cf);

  mbedtls_x509_crt cli_crt; mbedtls_x509_crt_init(&cli_crt);
  mbedtls_pk_context cli_pk; mbedtls_pk_init(&cli_pk);
  mbedtls_entropy_context ent; mbedtls_entropy_init(&ent);
  mbedtls_ctr_drbg_context drbg; mbedtls_ctr_drbg_init(&drbg);
  mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &ent, (const unsigned char*)"nj_nx", 5);

  if(mbedtls_x509_crt_parse(&cli_crt, (const unsigned char*)pem_buf, pem_len+1)!=0 ||
     mbedtls_pk_parse_keyfile(&cli_pk, "sdmc:/switch/nightjar/key.pem", nullptr, mbedtls_ctr_drbg_random, &drbg)!=0){
    mbedtls_x509_crt_free(&cli_crt); mbedtls_pk_free(&cli_pk); mbedtls_ctr_drbg_free(&drbg); mbedtls_entropy_free(&ent);
    return "Failed parsing local X.509 cert/key";
  }

  uint8_t salt[NJ_B16], seed_in[NJ_B32], sha_key[NJ_B32], chal[NJ_B16], enc_chal[NJ_B16], csec[NJ_B16];
  csrngGetRandomBytes(salt, NJ_B16); csrngGetRandomBytes(chal, NJ_B16); csrngGetRandomBytes(csec, NJ_B16);
  memcpy(seed_in, salt, NJ_B16); memcpy(seed_in+NJ_B16, pin4, NJ_B4);
  mbedtls_sha256(seed_in, 20, sha_key, 0);

  std::string base = std::string("http://")+host+":47989/pair?uniqueid=0123456789ABCDEF&devicename=NightjarSwitch&updateState=1";
  // Stage 1: Blocks up to 45s while user enters 4-digit PIN on Rubylight/Sunshine host UI (:47990)
  std::string r1 = nj_http(base+"&phrase=getservercert&salt="+nj_hex_enc(salt,NJ_B16)+"&clientcert="+nj_hex_enc((const uint8_t*)pem_buf,pem_len), 45, false);
  if(nj_xml_tag(r1,"paired")!="1"){
    mbedtls_x509_crt_free(&cli_crt); mbedtls_pk_free(&cli_pk); mbedtls_ctr_drbg_free(&drbg); mbedtls_entropy_free(&ent);
    return "Stage 1 timeout/rejected — enter PIN in Rubylight (:47990)";
  }

  // Stage 2: AES-128-ECB Client Challenge
  nj_aes_ecb(sha_key, chal, enc_chal, NJ_B16, MBEDTLS_AES_ENCRYPT);
  std::string r2 = nj_http(base+"&clientchallenge="+nj_hex_enc(enc_chal,NJ_B16), 10, false);
  auto cresp = nj_hex_dec(nj_xml_tag(r2,"challengeresponse"));
  if(nj_xml_tag(r2,"paired")!="1" || cresp.size()<NJ_B48){
    mbedtls_x509_crt_free(&cli_crt); mbedtls_pk_free(&cli_pk); mbedtls_ctr_drbg_free(&drbg); mbedtls_entropy_free(&ent);
    return "Stage 2 challenge rejected (wrong PIN?)";
  }
  uint8_t dec_resp[NJ_B48]={0}; nj_aes_ecb(sha_key, cresp.data(), dec_resp, NJ_B48, MBEDTLS_AES_DECRYPT);

  // Stage 3: SHA256(server_challenge_16 || client_cert_sig || client_secret_16)
  std::vector<uint8_t> s3_in;
  s3_in.insert(s3_in.end(), dec_resp+NJ_B32, dec_resp+NJ_B48);
  s3_in.insert(s3_in.end(), cli_crt.sig.p, cli_crt.sig.p + cli_crt.sig.len);
  s3_in.insert(s3_in.end(), csec, csec+NJ_B16);
  uint8_t s3_hash[NJ_B32], s3_enc[NJ_B32];
  mbedtls_sha256(s3_in.data(), s3_in.size(), s3_hash, 0);
  nj_aes_ecb(sha_key, s3_hash, s3_enc, NJ_B32, MBEDTLS_AES_ENCRYPT);
  std::string r3 = nj_http(base+"&serverchallengeresp="+nj_hex_enc(s3_enc,NJ_B32), 10, false);
  if(nj_xml_tag(r3,"paired")!="1"){
    mbedtls_x509_crt_free(&cli_crt); mbedtls_pk_free(&cli_pk); mbedtls_ctr_drbg_free(&drbg); mbedtls_entropy_free(&ent);
    return "Stage 3 response rejected by host";
  }

  // Stage 4: RSA-2048 SHA256 Signature of client_secret
  uint8_t csec_h[NJ_B32], sig[NJ_B512]; size_t sig_len=0;
  mbedtls_sha256(csec, NJ_B16, csec_h, 0);
  mbedtls_pk_sign(&cli_pk, MBEDTLS_MD_SHA256, csec_h, NJ_B32, sig, NJ_B512, &sig_len, mbedtls_ctr_drbg_random, &drbg);
  std::vector<uint8_t> s4_pay(csec, csec+NJ_B16); s4_pay.insert(s4_pay.end(), sig, sig+sig_len);
  std::string r4 = nj_http(base+"&clientpairingsecret="+nj_hex_enc(s4_pay.data(),s4_pay.size()), 10, false);

  // Stage 5: Mutual-TLS HTTPS Finalize (:47984)
  std::string r5 = nj_http(std::string("https://")+host+":47984/pair?uniqueid=0123456789ABCDEF&devicename=NightjarSwitch&updateState=1&phrase=pairchallenge", 10, true);
  mbedtls_x509_crt_free(&cli_crt); mbedtls_pk_free(&cli_pk); mbedtls_ctr_drbg_free(&drbg); mbedtls_entropy_free(&ent);
  return (nj_xml_tag(r4,"paired")=="1" && nj_xml_tag(r5,"paired")=="1") ? std::string("Paired with Rubylight/PC at ")+host+"!" : "Stage 5 mTLS verify failed";
}

// Live Mid-Stream Dynamic Bitrate Adjustment for Rubylight / Sunshine / Apollo Hosts
static void nj_rubylight_set_bitrate(const char* host, int kbps){
  nj_http(std::string("https://")+host+":47984/reconfigure?uniqueid=0123456789ABCDEF&bitrate="+std::to_string(kbps), 1, true);
}
// === END OF RUBYLIGHT_PAIR.HPP ===
