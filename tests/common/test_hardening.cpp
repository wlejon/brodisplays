#include "check.h"
#include "brodisplays/backlight.h"
#include "brodisplays/edid.h"
#include "brodisplays/event_queue.h"
#include "common/color_temperature.h"
#include "common/revert_timer.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <thread>
#include <vector>

namespace {

void fix_checksum(uint8_t* block) {
    uint32_t sum = 0;
    for (size_t i = 0; i < 127; ++i) sum += block[i];
    block[127] = static_cast<uint8_t>((256 - (sum & 0xFF)) & 0xFF);
}

std::vector<uint8_t> make_base_edid() {
    std::vector<uint8_t> e(128, 0);
    const uint8_t hdr[8] = {0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00};
    for (size_t i = 0; i < 8; ++i) e[i] = hdr[i];
    // High bit set on serial byte 15 (0xFF) — previously signed left-shift UB
    e[12] = 0x11;
    e[13] = 0x22;
    e[14] = 0x33;
    e[15] = 0xFF;
    fix_checksum(e.data());
    return e;
}

}  // namespace

int main() {
    // 1. EDID parser adversarial inputs
    {
        brodisplays::EdidInfo info;
        info.monitor_name = "STALE";
        CHECK(!brodisplays::parse_edid(nullptr, 0, info));
        CHECK(info.monitor_name.empty());

        for (size_t sz : {size_t(0), size_t(1), size_t(7), size_t(8), size_t(127)}) {
            std::vector<uint8_t> buf(sz, 0xFF);
            CHECK(!brodisplays::parse_edid(buf.data(), buf.size(), info));
            CHECK(brodisplays::extract_edid_modes(buf.data(), buf.size()).empty());
        }

        // Valid base EDID with serial MSB set (0xFF332211)
        auto base = make_base_edid();
        CHECK(brodisplays::parse_edid(base.data(), base.size(), info));
        CHECK_EQ(info.serial_number, 0xFF332211u);
        // Zeroed standard timing slots must not produce bogus 248x155 modes
        CHECK(brodisplays::extract_edid_modes(base.data(), base.size()).empty());

        // Bad checksum must also reject extract_edid_modes
        auto bad_csum = base;
        bad_csum[127] ^= 1;
        CHECK(!brodisplays::parse_edid(bad_csum.data(), bad_csum.size(), info));
        CHECK(brodisplays::extract_edid_modes(bad_csum.data(), bad_csum.size()).empty());

        // Bogus oversized extension blob must cap raw_bytes cleanly
        std::vector<uint8_t> huge(100000, 0);
        for (size_t i = 0; i < 128; ++i) huge[i] = base[i];
        huge[126] = 255;  // claim 255 extension blocks
        fix_checksum(huge.data());
        CHECK(brodisplays::parse_edid(huge.data(), huge.size(), info));
        CHECK(info.raw_bytes.size() <= 256u * 128u);

        // DTD extreme/zero fields must not divide by zero or overflow
        auto dtd = base;
        dtd[0x36] = 0xFF;
        dtd[0x37] = 0xFF;  // max pixel clock
        dtd[0x38] = 0x00;
        dtd[0x39] = 0x00;
        dtd[0x3A] = 0x00;  // h_active=0, h_blank=0 -> h_total=0
        dtd[0x3B] = 0x00;
        dtd[0x3C] = 0x00;
        dtd[0x3D] = 0x00;
        fix_checksum(dtd.data());
        CHECK(brodisplays::extract_edid_modes(dtd.data(), dtd.size()).empty());
    }

    // 2. Backlight NaN / Inf / inverted min/max
    {
        const double nan = std::numeric_limits<double>::quiet_NaN();
        const double inf = std::numeric_limits<double>::infinity();
        CHECK_EQ(brodisplays::BacklightDevice::calculate_raw(nan, 10, 100, brodisplays::BrightnessCurve::Linear), 10u);
        CHECK_EQ(brodisplays::BacklightDevice::calculate_raw(nan, 10, 100, brodisplays::BrightnessCurve::Perceptual), 10u);
        CHECK_EQ(brodisplays::BacklightDevice::calculate_raw(inf, 10, 100, brodisplays::BrightnessCurve::Perceptual), 100u);
        CHECK_EQ(brodisplays::BacklightDevice::calculate_raw(-inf, 10, 100, brodisplays::BrightnessCurve::Perceptual), 10u);
        CHECK_EQ(brodisplays::BacklightDevice::calculate_raw(0.5, 100, 10, brodisplays::BrightnessCurve::Linear), 100u);
        CHECK_EQ(brodisplays::BacklightDevice::calculate_normalized(50, 100, 10, brodisplays::BrightnessCurve::Linear), 1.0);
        CHECK_EQ(brodisplays::BacklightDevice::calculate_normalized(0, 0, 0, brodisplays::BrightnessCurve::Perceptual), 0.0);
    }

    // 3. Color temperature extremes
    {
        for (uint32_t k : {0u, 1u, 1000u, 6500u, 10000u, 1000000u, UINT32_MAX}) {
            double r = -1, g = -1, b = -1;
            brodisplays::kelvin_to_rgb(k, r, g, b);
            CHECK(std::isfinite(r) && r >= 0.0 && r <= 1.0);
            CHECK(std::isfinite(g) && g >= 0.0 && g <= 1.0);
            CHECK(std::isfinite(b) && b >= 0.0 && b <= 1.0);
        }
    }

    // 4. RevertManager extreme timeouts + concurrent event queue churn (TSan)
    {
        brodisplays::MessageQueue<brodisplays::DisplayEvent> q;
        brodisplays::RevertManager rm(q);
        // Extreme max/negative timeouts must not overflow steady_clock::time_point
        rm.start_temporary("disp-1", std::chrono::milliseconds::max(),
                           [] { return brodisplays::Result::success(); });
        CHECK(rm.confirm().ok);
        std::atomic<bool> rolled_back{false};
        rm.start_temporary("disp-2", std::chrono::milliseconds(-5000),
                           [&] {
                               rolled_back.store(true, std::memory_order_release);
                               return brodisplays::Result::success();
                           });
        // Negative timeout clamps to 0ms so the timer thread (or explicit revert) triggers rollback.
        (void)rm.revert();
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (!rolled_back.load(std::memory_order_acquire) &&
               std::chrono::steady_clock::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        CHECK(rolled_back.load(std::memory_order_acquire));

        // Concurrent producers/consumers on MessageQueue (hotplug churn)
        std::atomic<bool> done{false};
        std::thread prod([&] {
            for (int i = 0; i < 400; ++i) {
                brodisplays::DisplaysSnapshot snap;
                brodisplays::DisplayInfo d;
                d.id = "DP-" + std::to_string(i & 3);
                snap.displays.push_back(std::move(d));
                q.push(brodisplays::DisplaysChanged{std::move(snap)});
            }
            done.store(true, std::memory_order_release);
        });
        size_t total = 0;
        while (!done.load(std::memory_order_acquire) || q.size() > 0) {
            total += q.drain().size();
        }
        prod.join();
        total += q.drain().size();
        CHECK(total >= 400);
    }

    return bstest::finish("test_hardening");
}
