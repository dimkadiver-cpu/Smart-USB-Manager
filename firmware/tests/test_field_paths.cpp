#include "field_paths.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace smartusb;
int main(){
    assert(field_path("logger/POC.CSV"));
    assert(field_path("logger/Data Log (1).csv"));
    assert(field_path("Backup/2026/12/2026-12.csv"));
    assert(field_path("Backup/2026/12/Originali/test.CSV"));
    for(const char *p:{"logger/../a.csv","logger/a/b.csv","logger/a\\b.csv","logger/.csv","logger/a..csv","logger/a .csv","Backup/0000/12/0000-12.csv","Backup/2026/13/2026-13.csv","Backup/2026/12/2026-11.csv","Backup/2026/12/Originali/../x.csv","/sd/logger/a.csv","logger/a%2fcsv"})assert(!field_path(p));
    char decoded[FIELD_PATH_MAX]{};
    assert(decode_field_id("6c6f676765722f504f432e435356",decoded));
    assert(!decode_field_id("00",decoded));
    assert(!decode_field_id("6z",decoded));
    assert(!decode_field_id("a",decoded));
    puts("PASS field paths and hex tokens");
}
