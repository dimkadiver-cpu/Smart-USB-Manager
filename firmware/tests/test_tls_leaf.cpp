#include "tls_leaf_policy.hpp"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>
#include "psa/crypto.h"
static std::vector<uint8_t> pem(const char *path){
    std::ifstream f(path,std::ios::binary);
    assert(f.good());
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)),{});
    data.push_back(0);return data;
}
int main(int argc,char **argv){
    assert(argc==7);
    assert(psa_crypto_init()==PSA_SUCCESS);
    auto ca=pem(argv[1]);auto original=pem(argv[2]);auto renewed=pem(argv[3]);
    auto wrong_key=pem(argv[4]);auto wrong_ca=pem(argv[5]);auto missing_ap=pem(argv[6]);
    uint8_t spki[32]{};
    auto valid=[&](const std::vector<uint8_t>& cert,bool initial=false){
        return smartusb::tls_validate_leaf(cert.data(),cert.size(),ca.data(),ca.size(),spki,initial);
    };
    assert(valid(original,true));assert(valid(renewed));
    assert(!valid(wrong_key));assert(!valid(wrong_ca));assert(!valid(missing_ap));
    renewed[renewed.size()/2]^=1;assert(!valid(renewed));
    std::puts("PASS mbedTLS leaf policy: stable DNS/AP, same key, same CA, tampering rejected");
}
