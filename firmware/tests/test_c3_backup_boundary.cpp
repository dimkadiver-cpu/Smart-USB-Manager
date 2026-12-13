#include "c3_backup_boundary_nvs.hpp"
#include <cassert>
#include <cstdio>
using namespace smartusb::c3;
int main(){
    fake_nvs::reset();BackupBoundary b;
    const int nov=month_index("2026-11"),dec=month_index("2026-12"),jan=month_index("2027-01");
    assert(BoundaryNvs::read(b)==BoundaryState::UNKNOWN);
    assert(!BoundaryNvs::begin_publication("2026-12"));
    assert(fake_nvs::writes==0);
    assert(BoundaryNvs::reconcile({-1})&&BoundaryNvs::read(b)==BoundaryState::VALID&&b.through==-1);
    assert(new_closure_after_boundary("2026-11",b));
    fake_nvs::fail_commit=true;assert(!BoundaryNvs::begin_publication("2026-12"));
    fake_nvs::fail_commit=false;
    assert(BoundaryNvs::read(b)==BoundaryState::VALID&&b.through==-1);
    fake_nvs::fail_write=true;assert(!BoundaryNvs::begin_publication("2026-12"));
    fake_nvs::fail_write=false;assert(BoundaryNvs::begin_publication("2026-12"));
    assert(BoundaryNvs::read(b)==BoundaryState::VALID&&b.through==dec);
    auto writes=fake_nvs::writes;
    assert(BoundaryNvs::begin_publication("2026-11")&&fake_nvs::writes==writes);
    assert(!BoundaryNvs::reconcile({nov})&&!BoundaryNvs::reconcile({-1}));
    assert(!new_closure_after_boundary("2026-12",b)&&!new_closure_after_boundary("2026-11",b));
    assert(new_closure_after_boundary("2027-01",b));
    assert(ReceiptNvs::save({nov,0}));
    assert(ReceiptNvs::invalidate()); // destination change must not lower watermark
    assert(BoundaryNvs::read(b)==BoundaryState::VALID&&b.through==dec);
    assert(BoundaryNvs::require_review()&&BoundaryNvs::review_required());
    assert(!BoundaryNvs::consistent(b)&&!BoundaryNvs::begin_publication("2027-01"));
    assert(BoundaryNvs::read(b)==BoundaryState::VALID&&b.through==dec);
    assert(!BoundaryNvs::reconcile({nov}));
    // A legacy image may have started a partial Jan copy without a receipt.
    assert(BoundaryNvs::reconcile({jan})&&!BoundaryNvs::review_required());
    assert(BoundaryNvs::consistent(b)&&b.through==jan);
    assert(BoundaryNvs::begin_publication("2027-01"));
    assert(BoundaryNvs::read(b)==BoundaryState::VALID&&b.through==jan);
    fake_nvs::fail_read=true;assert(!BoundaryNvs::begin_publication("2027-02"));
    fake_nvs::fail_read=false;
    fake_nvs::reset();assert(ReceiptNvs::save({dec,0}));
    assert(!BoundaryNvs::reconcile({-1})&&!BoundaryNvs::reconcile({nov}));
    assert(BoundaryNvs::reconcile({dec}));
    assert(ReceiptNvs::save({jan,0})); // receipt from a later legacy publication
    assert(!BoundaryNvs::begin_publication("2027-02"));
    assert(BoundaryNvs::reconcile({jan}));
    fake_nvs::values["backup_max_v1"][6]=0;
    assert(BoundaryNvs::read(b)==BoundaryState::INVALID);
    assert(!BoundaryNvs::begin_publication("2027-02")&&!BoundaryNvs::reconcile({jan}));
    assert(!decode_boundary(0,b)&&!encode_boundary({0}));
    assert(decode_boundary(encode_boundary({month_index("9999-12")}),b));
    std::puts("PASS C3 monotonic backup publication boundary and persistence failures");
}
