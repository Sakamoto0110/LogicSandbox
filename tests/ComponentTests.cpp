#include "CatalogBench.hpp"

#include <array>
#include <bit>
#include <cmath>
#include <set>

using catalog_test::Bench;

TEST(CatalogComponentConstantsAndBusEncoding) {
    Bench rails("constant"), tri("tri-state buffer"), resolver("bus resolver");
    CHECK(rails.inputs.empty() && !rails.Read("LOW") && rails.Read("HIGH"));
    for (int v = 0; v < 16; ++v) {
        const bool a = v & 1, ea = v & 2, b = v & 4, eb = v & 8;
        tri.Set("D", a); tri.Set("EN", ea); tri.Settle();
        CHECK(tri.Read("Y") == (a && ea) && tri.Read("DRIVE") == ea && tri.Read("Z") != ea);
        resolver.Set("A", a); resolver.Set("EA", ea); resolver.Set("B", b); resolver.Set("EB", eb); resolver.Settle();
        CHECK(resolver.Read("CONFLICT") == (ea && eb && a != b));
        CHECK(resolver.Read("Z") == (!ea && !eb));
        CHECK(resolver.Read("Y") == ((a && ea) || (b && eb)));
    }
}

TEST(CatalogComponentFourBitCombinationalLogic) {
    Bench pri("priority encoder"), leading("leading zero counter"), trailing("trailing zero counter");
    Bench population("population counter"), reverse("bit reverser"), sign("sign extender"), zero("zero extender");
    Bench generator("parity generator"), checker("parity checker"), mask("bit mask generator");
    for (int v = 0; v < 16; ++v) {
        for (auto* chip : {&pri, &leading, &trailing, &population, &reverse, &sign, &zero, &generator, &checker}) {
            chip->Word("D", v); chip->Settle();
        }
        CHECK(pri.Read("VALID") == (v != 0));
        CHECK(pri.Value("Y", 2) == (v == 0 ? 0 : std::bit_width(static_cast<unsigned>(v)) - 1));
        CHECK(leading.Value("N", 3) == 4 - std::bit_width(static_cast<unsigned>(v)));
        CHECK(trailing.Value("N", 3) == (v ? std::countr_zero(static_cast<unsigned>(v)) : 4));
        CHECK(population.Value("N", 3) == std::popcount(static_cast<unsigned>(v)));
        CHECK(sign.Value("Y", 8) == (v & 8 ? v + 240 : v));
        CHECK(zero.Value("Y", 8) == v);
        CHECK(reverse.Value("Y") == ((v >> 3) | ((v & 4) >> 1) | ((v & 2) << 1) | ((v & 1) << 3)));
        const bool parity = std::popcount(static_cast<unsigned>(v)) % 2 != 0;
        CHECK(generator.Read("P") == parity);
        checker.Set("P", parity); checker.Settle(); CHECK(!checker.Read("ERR"));
        checker.Set("P", !parity); checker.Settle(); CHECK(checker.Read("ERR"));
        mask.Word("N", v & 7, 3); mask.Settle();
        CHECK(mask.Value("Y") == (((1 << (v & 7)) - 1) & 15));
    }
}

TEST(CatalogComponentShiftersAndBitFields) {
    Bench shift("barrel shifter"), rotate("rotator"), select("bit selector"), extract("bit extractor"), insert("bit inserter");
    for (int v = 0; v < 128; ++v) {
        const int d = v & 15, s = (v >> 4) & 3;
        const bool right = v & 64;
        shift.Set("RIGHT", right); rotate.Set("RIGHT", right); insert.Set("BIT", right);
        for (auto* chip : {&shift, &rotate, &select, &extract, &insert}) {
            chip->Word("D", d); chip->Word("S", s, 2); chip->Settle();
        }
        const int left = right ? 4 - s : s;
        CHECK(shift.Value("Y") == ((right ? d >> s : d << s) & 15));
        CHECK(rotate.Value("Y") == (((d << left) | (d >> (4 - left))) & 15));
        CHECK(select.Read("Y") == ((d >> s) & 1));
        CHECK(extract.Value("Y", 2) == ((d >> s) & 3));
        CHECK(insert.Value("Y") == ((d & ~(1 << s)) | (static_cast<int>(right) << s)));
    }
}

TEST(CatalogComponentMultiplicationAndDivision) {
    Bench mult("multiplier 2"), signedMult("integer multiplication unit");
    for (int v = 0; v < 16; ++v) {
        const int a = v & 3, b = v >> 2;
        for (auto* chip : {&mult, &signedMult}) {
            chip->Word("A", a, 2); chip->Word("B", b, 2); chip->Settle();
        }
        CHECK(mult.Value("P") == a * b);
        CHECK(signedMult.Value("P") == ((((a ^ 2) - 2) * ((b ^ 2) - 2)) & 15));
    }
    for (const bool sign : {false, true}) {
        Bench divider(sign ? "integer division unit" : "divider 4");
        for (int v = 0; v < 256; ++v) {
            const int a = sign ? ((v & 15) ^ 8) - 8 : v & 15;
            const int b = sign ? ((v >> 4) ^ 8) - 8 : v >> 4;
            divider.Word("A", a); divider.Word("B", b); divider.Settle();
            CHECK(divider.Read("DIV0") == (b == 0));
            CHECK(divider.Value() == ((b ? a / b : 0) & 15));
            CHECK(divider.Value("R") == ((b ? a % b : a) & 15));
            if (sign) CHECK(divider.Read("OV") == (a == -8 && b == -1));
        }
    }
}

TEST(CatalogComponentClockedSequences) {
    Bench sr("sr flip-flop");
    sr.Pulse("CLR");
    sr.Set("S", true); sr.Settle(); CHECK(!sr.Read("Q"));
    sr.Pulse("CLK"); CHECK(sr.Read("Q"));
    sr.Set("S", false); sr.Settle(); sr.Pulse("CLK"); CHECK(sr.Read("Q"));
    sr.Set("S", true); sr.Set("R", true); sr.Settle(); sr.Pulse("CLK"); CHECK(!sr.Read("Q"));
    Bench up("up down counter"), ring("ring counter"), johnson("johnson counter");
    Bench lfsr("lfsr"), freq("frequency divider");
    up.Set("EN", true);
    std::set<int> sequence;
    for (auto* chip : {&up, &ring, &johnson, &lfsr, &freq}) chip->Pulse("CLR");
    int twisted = 0;
    for (int i = 1; i <= 16; ++i) {
        for (auto* chip : {&up, &ring, &johnson, &lfsr, &freq}) chip->Pulse("CLK");
        twisted = ((twisted << 1) & 15) | ((twisted & 8) ? 0 : 1);
        CHECK(up.Value() == (i & 15));
        CHECK(ring.Value() == (1 << ((i - 1) & 3)));
        CHECK(johnson.Value() == twisted);
        CHECK(lfsr.Value() != 0);
        if (i <= 15) sequence.insert(lfsr.Value());
        for (int bit = 0; bit < 4; ++bit)
            CHECK(freq.Read(std::format("DIV{}", 2 << bit)) == ((i >> bit) & 1));
    }
    CHECK(sequence.size() == 15 && lfsr.Value() == 1);
    up.Set("DOWN", true); up.Settle(); up.Pulse("CLK"); CHECK(up.Value() == 15);
    up.Set("EN", false); up.Settle(); up.Pulse("CLK"); CHECK(up.Value() == 15);
}

TEST(CatalogComponentSampledControlSignals) {
    Bench edge("edge detector"), pulse("pulse generator"), sync("synchronizer");
    for (auto* chip : {&edge, &pulse, &sync}) chip->Pulse("CLR");
    for (int i = 0; i < 5; ++i) {
        const bool d = i < 3;
        edge.Set("D", d); pulse.Set("TRIG", d); sync.Set("D", d);
        for (auto* chip : {&edge, &pulse, &sync}) { chip->Settle(); chip->Pulse("CLK"); }
        CHECK(edge.Read("RISE") == (i == 0));
        CHECK(edge.Read("FALL") == (i == 3));
        CHECK(pulse.Read("PULSE") == (i < 2));
        CHECK(sync.Read("STAGE1") == d);
        CHECK(sync.Read("Q") == (i > 0 && i < 4));
    }
    Bench fsm("fsm");
    fsm.Pulse("CLR"); CHECK(fsm.Read("IDLE") && !fsm.Read("RUN") && !fsm.Read("ACK"));
    fsm.Set("START", true); fsm.Settle(); fsm.Pulse("CLK"); CHECK(fsm.Read("RUN"));
    fsm.Set("START", false); fsm.Settle(); fsm.Pulse("CLK"); CHECK(fsm.Read("RUN"));
    fsm.Set("DONE", true); fsm.Settle(); fsm.Pulse("CLK"); CHECK(fsm.Read("ACK") && !fsm.Read("RUN"));
    fsm.Pulse("CLK"); CHECK(fsm.Read("IDLE") && !fsm.Read("ACK"));
}

TEST(CatalogComponentRegisterFileAndMemoryPorts) {
    Bench reg("register file");
    reg.Pulse("CLR"); reg.Set("WE", true);
    for (int i = 0; i < 4; ++i) {
        reg.Word("WA", i, 2); reg.Word("D", 5 * i); reg.Settle(); reg.Pulse("CLK");
    }
    for (int i = 0; i < 16; ++i) {
        reg.Word("RA", i & 3, 2); reg.Word("RB", i >> 2, 2); reg.Settle();
        CHECK(reg.Value("A") == 5 * (i & 3) && reg.Value("B") == 5 * (i >> 2));
    }
    Bench dual("dual-port ram");
    dual.Pulse("CLR");
    dual.Word("A", 1, 2); dual.Word("B", 3, 2); dual.Word("DA", 7); dual.Word("DB", 9);
    dual.Set("WA", true); dual.Set("WB", true); dual.Settle(); dual.Pulse("CLK");
    CHECK(!dual.Read("CLASH") && dual.Value("QA") == 7 && dual.Value("QB") == 9);
    dual.Word("B", 1, 2); dual.Word("DB", 12); dual.Settle();
    CHECK(dual.Read("CLASH")); dual.Pulse("CLK");
    CHECK(dual.Value("QA") == 12 && dual.Value("QB") == 12);
    dual.Set("WB", false); dual.Word("B", 3, 2); dual.Settle();
    CHECK(!dual.Read("CLASH") && dual.Value("QB") == 9);
    Bench sram("sram");
    for (int i = 0; i < 2; ++i) {
        sram.Set("A", i != 0); sram.Word("D", i == 0 ? 6 : 9); sram.Settle();
        sram.Pulse("WE");
    }
    sram.Word("D", 0); sram.Settle(); CHECK(sram.Value() == 9);
    sram.Set("A", false); sram.Settle(); CHECK(sram.Value() == 6);
}

TEST(CatalogComponentQueuesBoundaryAndSimultaneousRequests) {
    for (const bool lifo : {false, true}) {
        Bench queue(lifo ? "lifo" : "fifo");
        queue.Pulse("CLR");
        std::vector<int> model;
        for (int v : {2, 3, 1, 1, 3, 2, 1, 2, 3, 2, 2, 0, 1, 1, 2, 2}) {
            const int d = (model.empty() ? 3 : model.back() + 4) & 15;
            queue.Set("PUSH", v & 1); queue.Set("POP", v & 2); queue.Word("D", d);
            queue.Settle(); queue.Pulse("CLK");
            if ((v & 2) && !model.empty()) model.erase(lifo ? model.end() - 1 : model.begin());
            if ((v & 1) && model.size() < 2) model.push_back(d);
            CHECK(queue.Read("FULL") == (model.size() == 2));
            CHECK(queue.Read("EMPTY") == model.empty());
            CHECK(queue.Value() == (model.empty() ? 0 : lifo ? model.back() : model.front()));
        }
    }
    Bench ring("circular buffer");
    ring.Pulse("CLR"); ring.Set("WE", true);
    for (int i = 1; i <= 9; ++i) {
        ring.Word("D", i); ring.Settle(); ring.Pulse("CLK");
        CHECK(ring.Value("NEXT", 2) == i % 4);
        for (int age = 0; age < 4; ++age) {
            ring.Word("AGE", age, 2); ring.Settle();
            CHECK(ring.Value() == std::max(0, i - age));
        }
    }
}

TEST(CatalogComponentBanksAndControllers) {
    Bench banks("memory bank");
    banks.Pulse("CLR"); banks.Set("WE", true);
    for (int i = 0; i < 8; ++i) {
        banks.Set("BANK", i & 4); banks.Word("A", i & 3, 2); banks.Word("D", 15 - i); banks.Settle(); banks.Pulse("CLK");
    }
    banks.Set("WE", false);
    for (int i = 7; i >= 0; --i) {
        banks.Set("BANK", i & 4); banks.Word("A", i & 3, 2); banks.Settle(); CHECK(banks.Value() == 15 - i);
    }
    Bench control("memory controller");
    control.Pulse("CLR"); control.Set("REQ", true); control.Settle();
    CHECK(control.Read("RD") && !control.Read("WE"));
    control.Pulse("CLK"); CHECK(!control.Read("RD") && control.Read("ACK"));
    control.Pulse("CLK"); CHECK(!control.Read("ACK") && !control.Read("RD"));
    control.Set("REQ", false); control.Settle(); control.Pulse("CLK");
    control.Set("REQ", true); control.Set("WR", true); control.Settle();
    CHECK(control.Read("WE") && !control.Read("RD"));
}

TEST(CatalogComponentCacheReplacementAndMissHandshake) {
    Bench cache("cache");
    cache.Pulse("CLR"); CHECK(cache.Read("MISS") && !cache.Read("HIT"));
    cache.Set("FILL", true);
    for (int i = 0; i < 3; ++i) {
        cache.Word("A", i, 2); cache.Word("D", 7 + i); cache.Settle(); CHECK(cache.Read("MISS"));
        cache.Pulse("CLK"); CHECK(cache.Read("HIT") && cache.Value() == 7 + i);
    }
    cache.Set("FILL", false);
    cache.Word("A", 0, 2); cache.Settle(); CHECK(cache.Read("MISS") && cache.Value() == 0);
    cache.Word("A", 1, 2); cache.Settle(); CHECK(cache.Read("HIT") && cache.Value() == 8);
    cache.Set("INV", true); cache.Settle(); cache.Pulse("CLK"); CHECK(cache.Read("MISS"));
    Bench controller("cache controller");
    controller.Pulse("CLR"); controller.Set("REQ", true); controller.Set("HIT", true); controller.Settle();
    CHECK(controller.Read("ACK") && !controller.Read("WAIT") && !controller.Read("FETCH"));
    controller.Set("HIT", false); controller.Settle(); CHECK(controller.Read("WAIT") && controller.Read("FETCH"));
    controller.Pulse("CLK"); controller.Set("REQ", false); controller.Settle(); controller.Pulse("CLK");
    CHECK(controller.Read("WAIT") && controller.Read("FETCH"));
    controller.Set("READY", true); controller.Settle();
    CHECK(controller.Read("FILL") && controller.Read("ACK") && !controller.Read("WAIT"));
    controller.Pulse("CLK"); CHECK(!controller.Read("FETCH") && !controller.Read("FILL"));
}

TEST(CatalogComponentBusRoutingAndSerialOrder) {
    Bench bus("bus 4"), arb("bus arbiter"), cross("crossbar switch"), trans("bus transceiver");
    for (int v = 0; v < 16; ++v) {
        bus.Word("D", v); bus.Settle(); CHECK(bus.Value("Y") == v);
        arb.Word("R", v); arb.Settle();
        CHECK(arb.Read("VALID") == (v != 0) && arb.Value("G") == static_cast<int>(std::bit_floor(static_cast<unsigned>(v))));
        cross.Word("A", 1, 2); cross.Word("B", 2, 2); cross.Set("SX", v & 1); cross.Set("SY", v & 2); cross.Settle();
        CHECK(cross.Value("X", 2) == (v & 1 ? 2 : 1) && cross.Value("Y", 2) == (v & 2 ? 2 : 1));
        trans.Word("A", 11); trans.Word("B", 5); trans.Set("DIR", v & 1); trans.Set("EN", v & 2); trans.Settle();
        CHECK(trans.Read("OEA") == ((v & 3) == 3) && trans.Read("OEB") == ((v & 3) == 2));
        CHECK(trans.Value("TOA") == ((v & 3) == 3 ? 5 : 0) && trans.Value("TOB") == ((v & 3) == 2 ? 11 : 0));
    }
    Bench serial("serial to parallel"), parallel("parallel to serial");
    serial.Pulse("CLR"); parallel.Pulse("CLR");
    for (int v = 0; v < 16; ++v) {
        parallel.Word("D", v); parallel.Set("LOAD", true); parallel.Settle(); parallel.Pulse("CLK");
        parallel.Set("LOAD", false); parallel.Settle();
        for (int i = 0; i < 4; ++i) {
            CHECK(parallel.Read("SO") == ((v >> i) & 1));
            parallel.Pulse("CLK");
            serial.Set("SI", (v >> (3 - i)) & 1); serial.Settle(); serial.Pulse("CLK");
        }
        CHECK(!parallel.Read("SO") && serial.Value() == v);
    }
}

TEST(CatalogComponentAluFlagsAndVectorLanes) {
    Bench alu("alu"), flags("condition code unit"), vpu("vpu"), simd("simd");
    for (int v = 0; v < 256; ++v) {
        const int a = v & 15, b = v >> 4;
        for (auto* chip : {&alu, &flags, &vpu, &simd}) { chip->Word("A", a); chip->Word("B", b); }
        vpu.Settle(); CHECK(vpu.Value("Y", 5) == (a & 3) * (b & 3) + (a >> 2) * (b >> 2));
        for (int op = 0; op < 4; ++op) {
            alu.Word("OP", op, 2); alu.Settle();
            const int y = std::array{a + b, a - b, a & b, a ^ b}[op] & 15;
            const bool carry = op == 0 ? a + b > 15 : op == 1 && a >= b;
            CHECK(alu.Value("Y") == y && alu.Read("N") == (y >= 8) && alu.Read("Z") == (y == 0) && alu.Read("C") == carry);
            if (op >= 2) continue;
            const int sign = op == 1 ? -1 : 1;
            const int value = ((a ^ 8) - 8) + sign * ((b ^ 8) - 8);
            flags.Set("SUB", op != 0); flags.Settle();
            CHECK(flags.Read("Z") == (y == 0) && flags.Read("N") == (y >= 8) && flags.Read("C") == carry);
            CHECK(flags.Read("V") == (value > 7 || value < -8));
            simd.Set("SUB", op != 0); simd.Settle();
            const int expected = ((a + sign * b) & 3) | ((((a >> 2) + sign * (b >> 2)) & 3) << 2);
            CHECK(simd.Value("Y") == expected);
        }
    }
}

TEST(CatalogComponentFiniteFp4EveryPairAndOperation) {
    Bench fp("fpu");
    // Independent reference in exactly representable binary fractions.
    constexpr std::array values{0.0, 0.5, 1.0, 1.5, 2.0, 3.0, 4.0, 6.0};
    for (int v = 0; v < 512; ++v) {
        const int a = v & 15, b = (v >> 4) & 15;
        const bool multiply = v >= 256;
        fp.Word("A", a); fp.Word("B", b); fp.Set("MUL", multiply); fp.Settle();
        const double x = values[a & 7] * (a & 8 ? -1 : 1);
        const double y = values[b & 7] * (b & 8 ? -1 : 1);
        const double exact = multiply ? x * y : x + y;
        int nearest = 0;
        for (int i = 1; i < 8; ++i) {
            const double midpoint = 0.5 * (values[i] + values[i - 1]);
            if (std::abs(exact) > midpoint || (std::abs(exact) == midpoint && i % 2 == 0)) nearest = i;
        }
        CHECK(fp.Value("Y") == (nearest | (exact < 0 && nearest ? 8 : 0)));
        CHECK(fp.Read("OV") == (std::abs(exact) > 6));
    }
}

TEST(CatalogComponentAddressFlowAndWriteback) {
    Bench agu("agu"), branch("branch execution unit"), wb("writeback unit");
    for (int v = 0; v < 256; ++v) {
        const int base = v & 15, offset = v >> 4;
        agu.Word("B", base); agu.Word("I", offset & 3, 2); agu.Word("D", offset >> 2, 2); agu.Settle();
        CHECK(agu.Value("A") == ((base + 2 * (offset & 3) + (((offset >> 2) ^ 2) - 2)) & 15));
        const bool z = v & 1, nz = v & 2;
        branch.Word("BASE", base); branch.Word("OFF", offset); branch.Set("Z", z); branch.Set("NZ", nz); branch.Settle();
        CHECK(branch.Read("TAKEN") == (z != nz));
        CHECK(branch.Value("Y") == ((base + (z != nz ? offset : 0)) & 15));
        wb.Word("R", base); wb.Word("M", offset); wb.Word("RD", v & 3, 2);
        wb.Set("MEM", z); wb.Set("EN", v & 2); wb.Set("VALID", v & 4); wb.Settle();
        CHECK(wb.Value("D") == (z ? offset : base) && wb.Value("WA", 2) == (v & 3));
        CHECK(wb.Read("WE") == ((v & 6) == 6));
    }
}

TEST(CatalogComponentLoadStoreAndAccumulator) {
    Bench lsu("lsu"), mac("mac");
    lsu.Pulse("CLR"); mac.Pulse("CLR");
    lsu.Set("STORE", true); lsu.Set("VALID", true);
    for (int i = 0; i < 4; ++i) {
        lsu.Word("A", i, 2); lsu.Word("D", 5 * i); lsu.Settle(); lsu.Pulse("CLK"); CHECK(lsu.Read("DONE"));
    }
    lsu.Set("STORE", false);
    for (int i : {2, 1, 0, 3}) {
        lsu.Word("A", i, 2); lsu.Settle(); lsu.Pulse("CLK"); CHECK(lsu.Value() == i * 5);
    }
    lsu.Set("VALID", false); lsu.Word("A", 1, 2); lsu.Settle(); lsu.Pulse("CLK");
    CHECK(lsu.Value() == 15 && !lsu.Read("DONE"));
    int total = 0;
    for (int i = 0; i < 16; ++i) {
        const bool enabled = i != 10;
        mac.Set("EN", enabled); mac.Word("A", i & 3, 2); mac.Word("B", i >> 2, 2); mac.Settle(); mac.Pulse("CLK");
        if (enabled) total += (i & 3) * (i >> 2);
        CHECK(mac.Value() == (total & 15));
    }
}
