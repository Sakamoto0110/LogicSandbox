#include "CatalogBench.hpp"
#include "LessonPanel.hpp"
#include "logic_circuit/Circuit.hpp"

#include <array>
#include <fstream>
#include <format>
#include <sstream>

namespace {
using catalog_test::Bench;
using K = PieceKind;
using Key = pixie::Key;
struct ChipTest : Bench {
    using Bench::Bench;
    void Reset() { Pulse("CLR"); }
    void Tick() { Settle(); Pulse("CLK"); }
    void Byte(int d) { Word("D", d, 8); }
};

constexpr std::array program{0x15, 0x23, 0x71, 0x32, 0xae, 0x61, 0xba, 0xd4,
                             0xe4, 0xf0, 0x21, 0xc0, 0xf0, 0xf0, 0xf0, 0xf0};
constexpr std::array controlBits{"WA", "RD", "WR", "RWE", "BR", "JUMP", "CALL", "RET"};

void Flags(Bench& c, int bits) {
    c.Set("Z", bits & 1);
    c.Set("N", bits & 2);
    c.Set("C", bits & 4);
    c.Set("V", bits & 8);
}

void CheckCPU(Bench& cpu, int pc, int value) {
    CHECK(cpu.Value("PC") == pc);
    CHECK(cpu.Value("A") == value);
    CHECK(cpu.Value("OP") == (program[pc] >> 4));
    CHECK(cpu.Value("ARG") == (program[pc] & 15));
    CHECK(cpu.Read("HALT") == (pc == 9));
}
}

TEST(ProcessorFetchSelectsEachByteAndRedirectOverridesHold) {
    ChipTest pc("program counter"), inc("pc incrementer"), sel("next pc selector");
    ChipTest mem("instruction memory"), unit("instruction fetch unit");
    pc.Reset(); unit.Reset();
    pc.Set("EN", true); unit.Set("EN", true);
    for (int i = 0; i < 16; ++i) {
        pc.Word("D", i); pc.Tick();
        CHECK(pc.Value("PC") == i);
        inc.Word("PC", i); inc.Settle();
        CHECK(inc.Value("NEXT") == ((i + 1) & 15) && inc.Read("WRAP") == (i == 15));
        sel.Word("SEQ", i); sel.Word("TGT", i ^ 15);
        sel.Set("TAKE", i & 1); sel.Settle();
        CHECK(sel.Value("NEXT") == ((i & 1) ? (i ^ 15) : i));
        mem.Word("PC", i); mem.Settle();
        CHECK(mem.Value("I", 8) == program[i]);
        CHECK(unit.Value("PC") == i && unit.Value("I", 8) == program[i]);
        unit.Tick();
    }
    pc.Set("EN", false); pc.Word("D", 1); pc.Tick();
    CHECK(pc.Value("PC") == 15);
    unit.Set("EN", false); unit.Tick();
    CHECK(unit.Value("PC") == 0);
    unit.Word("TGT", 6); unit.Set("REDIR", true); unit.Tick();
    CHECK(unit.Value("PC") == 6 && unit.Value("I", 8) == 0xba);
}

TEST(ProcessorInstructionsRemainAtomicAcrossHoldsRefillsAndFlushes) {
    ChipTest ir("instruction register"), buffer("instruction buffer"), queue("instruction queue");
    ir.Reset(); buffer.Reset(); queue.Reset();
    ir.Byte(0xa5); ir.Set("EN", true); ir.Tick();
    ir.Byte(0x3c); ir.Set("EN", false); ir.Tick();
    CHECK(ir.Value("I", 8) == 0xa5);
    CHECK(buffer.Read("READY") && !buffer.Read("VALID"));
    buffer.Byte(0x15); buffer.Set("PUSH", true); buffer.Tick();
    CHECK(!buffer.Read("READY") && buffer.Read("VALID"));
    buffer.Byte(0xea); buffer.Tick();
    CHECK(buffer.Value("Q", 8) == 0x15);
    buffer.Set("POP", true); buffer.Tick();
    CHECK(buffer.Value("Q", 8) == 0xea && buffer.Read("VALID"));
    buffer.Set("FLUSH", true); buffer.Tick();
    CHECK(buffer.Value("Q", 8) == 0 && !buffer.Read("READY") && !buffer.Read("VALID"));
    buffer.Set("FLUSH", false); buffer.Set("POP", false); buffer.Tick();
    buffer.Set("PUSH", false); buffer.Set("POP", true); buffer.Tick();
    CHECK(!buffer.Read("VALID") && buffer.Read("READY"));
    CHECK(queue.Read("EMPTY"));
    queue.Set("PUSH", true);
    for (int b : {0xa5, 0x3c, 0xff}) { queue.Byte(b); queue.Tick(); }
    CHECK(queue.Read("FULL") && queue.Value("Q", 8) == 0xa5);
    queue.Set("POP", true); queue.Tick();
    CHECK(queue.Read("FULL") && queue.Value("Q", 8) == 0x3c);
    queue.Set("PUSH", false); queue.Tick();
    CHECK(queue.Value("Q", 8) == 0xff);
    queue.Tick(); CHECK(queue.Read("EMPTY"));
}

TEST(ProcessorDecodeAll256BytesAndEveryOperandMode) {
    ChipTest fields("instruction field extractor"), opcodes("opcode decoder"), decode("instruction decoder");
    ChipTest operand("operand decoder"), function("function decoder"), mode("addressing mode decoder");
    constexpr std::array modes{"NONE", "IMM", "DIRECT", "ABS", "REL", "LINK", "REG"};
    constexpr std::array which{0, 1, 1, 1, 1, 1, 2, 2, 3, 4, 4, 3, 5, 6, 6, 0};
    for (int op = 0; op < 16; ++op) {
        opcodes.Word("OP", op); opcodes.Settle();
        CHECK(opcodes.Value("Y", 16) == (1 << op));
        mode.Word("OP", op); mode.Settle();
        for (int j = 0; j < 7; ++j) CHECK(mode.Read(modes[j]) == (j == which[op]));
        for (int arg = 0; arg < 16; ++arg) {
            const int byte = op * 16 + arg;
            for (auto* b : {&fields, &decode, &operand}) {
                b->Word("I", byte, 8); b->Settle();
            }
            CHECK(fields.Value("OP") == op && fields.Value("ARG") == arg);
            CHECK(fields.Value("F", 2) == arg % 4 && fields.Value("R", 2) == arg / 4);
            CHECK(decode.Value("OP") == op && decode.Value("ARG") == arg);
            CHECK(decode.Read("WA") == ((op >= 1 && op <= 6) || op == 14));
            CHECK(decode.Read("STORE") == (op == 7) && decode.Read("HALT") == (op == 15));
            CHECK(decode.Read("BR") == (op == 9 || op == 10));
            CHECK(decode.Read("JUMP") == (op == 8 || op == 11 || op == 12));
            CHECK(operand.Value("LIT") == arg && operand.Value("ADDR", 2) == arg % 4);
            CHECK(operand.Value("R", 2) == arg / 4);
            CHECK(operand.Read("IMM") == (which[op] == 1) && operand.Read("MEM") == (which[op] == 2));
            CHECK(operand.Read("REG") == (which[op] == 6));
            function.Word("OP", op); function.Word("F", arg % 4, 2); function.Settle();
            const bool immediate = op >= 2 && op <= 5;
            const int alu = op == 14 ? arg % 4 : immediate ? op - 2 : 0;
            CHECK(function.Read("ACTIVE") == (immediate || op == 14));
            CHECK(function.Value("ALU", 2) == alu && decode.Value("ALU", 2) == alu);
        }
    }
}

TEST(ProcessorImmediateExtensionAndRegisterSelection) {
    ChipTest imm("immediate generator"), row("register address decoder");
    for (int value = 0; value < 32; ++value) {
        imm.Word("ARG", value); imm.Set("SIGN", value & 16); imm.Settle();
        CHECK(imm.Value("IMM", 8) == ((value & 15) | (value >= 24 ? 0xf0 : 0)));
    }
    for (int i = 0; i < 8; ++i) {
        row.Word("R", i, 2); row.Set("EN", i & 4); row.Settle();
        CHECK(row.Value("SEL") == (i >= 4 ? 1 << (i - 4) : 0));
    }
}

TEST(ProcessorControlWordsAndSuppressedWrites) {
    ChipTest word("control signal generator"), unit("control unit"), reg("control word register");
    reg.Reset();
    for (int op = 0; op < 16; ++op) {
        word.Word("OP", op); word.Settle();
        const std::array expected{(op >= 1 && op <= 6) || op == 14, op == 6, op == 7, op == 13,
                                  op == 9 || op == 10, op == 8 || op == 11 || op == 12, op == 11, op == 12};
        int mask = 0;
        for (int i = 0; i < 8; ++i) if (expected[i]) mask |= 1 << i;
        CHECK(word.Value("W", 8) == mask && word.Read("HALT") == (op == 15));
        reg.Byte(mask); reg.Set("EN", true); reg.Tick();
        reg.Byte(255); reg.Set("EN", false); reg.Tick();
        CHECK(reg.Value("Q", 8) == mask);
        for (int flags = 0; flags < 4; ++flags) {
            unit.Word("OP", op); unit.Set("VALID", flags & 1); unit.Set("STALL", flags & 2); unit.Settle();
            CHECK(unit.Read("PCEN") == (flags == 1 && op != 15));
            CHECK(unit.Read("HALT") == (op == 15 && (flags & 1)));
            for (int i = 0; i < 8; ++i) CHECK(unit.Read(controlBits[i]) == (flags == 1 && expected[i]));
        }
    }
}

TEST(ProcessorPhasesMicrobranchesAndMicroinstructionCapture) {
    ChipTest phases("instruction sequencer"), upc("microprogram counter"), rom("microcode rom");
    ChipTest micro("microcode sequencer"), latch("microinstruction register");
    phases.Reset(); micro.Reset(); upc.Reset(); latch.Reset();
    for (int k = 0; k < 6; ++k) {
        CHECK(phases.Read("FETCH") == (k % 3 == 0));
        CHECK(phases.Read("DECODE") == (k % 3 == 1));
        CHECK(phases.Read("EXEC") == (k % 3 == 2));
        phases.Set("HOLD", true); phases.Tick();
        CHECK(phases.Read("FETCH") == (k % 3 == 0));
        phases.Set("HOLD", false); phases.Tick();
    }
    upc.Set("EN", true);
    constexpr std::array next{1, 2, 3, 4, 5, 0, 0, 7};
    for (int i = 0; i < 8; ++i) {
        rom.Word("A", i, 3); rom.Settle();
        CHECK(rom.Value("W", 8) == (1 << i) && rom.Value("NEXT", 3) == next[i]);
        CHECK(rom.Read("TEST") == (i == 4));
        CHECK(upc.Value("U", 3) == i); upc.Tick();
    }
    CHECK(upc.Value("U", 3) == 0);
    upc.Set("LOAD", true); upc.Word("D", 5, 3); upc.Tick();
    upc.Set("EN", false); upc.Word("D", 1, 3); upc.Tick();
    CHECK(upc.Value("U", 3) == 5);
    latch.Set("EN", true); latch.Byte(0xa2); latch.Word("ADDR", 6, 3); latch.Set("TEST", true); latch.Tick();
    latch.Set("EN", false); latch.Byte(0); latch.Word("ADDR", 0, 3); latch.Set("TEST", false); latch.Tick();
    CHECK(latch.Value("W", 8) == 0xa2 && latch.Value("NEXT", 3) == 6 && latch.Read("COND"));
    micro.Set("EN", true);
    for (int z : {0, 1}) {
        micro.Set("Z", z != 0);
        for (int row : {0, 1, 2, 3, 4, 5 + z}) {
            micro.Settle();
            CHECK(micro.Value("U", 3) == row && micro.Value("W", 8) == (1 << row));
            CHECK(micro.Value("NEXT", 3) == (row == 4 ? 5 + z : next[row]));
            micro.Tick();
        }
        CHECK(micro.Value("U", 3) == 0);
    }
}

TEST(ProcessorStatusMasksAndEveryFlagCondition) {
    ChipTest status("status register"), flags("flags register"), condition("condition evaluator");
    status.Reset(); flags.Reset();
    status.Word("D", 15); status.Word("MASK", 5); status.Tick();
    CHECK(status.Value() == 5);
    status.Word("D", 8); status.Word("MASK", 9); status.Tick();
    CHECK(status.Value() == 12);
    for (int code = 0; code < 16; ++code) {
        const bool z = code & 1, n = code & 2, carry = code & 4, v = code & 8;
        Flags(flags, code); flags.Set("WE", true); flags.Tick();
        Flags(flags, code ^ 15); flags.Set("WE", false); flags.Tick();
        CHECK(flags.Read("QZ") == z && flags.Read("QN") == n && flags.Read("QC") == carry && flags.Read("QV") == v);
        Flags(condition, code);
        const std::array expected{true, z, !z, carry, !carry, n, v, n != v};
        for (int s = 0; s < 8; ++s) {
            condition.Word("SEL", s, 3); condition.Settle();
            CHECK(condition.Read("PASS") == expected[s]);
        }
    }
}

TEST(ProcessorRelativeAndAbsoluteControlFlow) {
    ChipTest branch("branch controller"), target("branch target generator"), jump("jump controller");
    for (int pc = 0; pc < 16; ++pc) {
        for (int delta = -8; delta <= 7; ++delta) {
            target.Word("PC", pc); target.Word("OFF", delta & 15); target.Settle();
            CHECK(target.Value("TGT") == ((pc + 1 + delta) & 15));
        }
    }
    jump.Word("ADDR", 5); jump.Word("RA", 13);
    for (int op = 0; op < 16; ++op) {
        jump.Word("OP", op); jump.Settle();
        CHECK(jump.Read("TAKE") == (op == 8 || op == 11 || op == 12));
        CHECK(jump.Read("SAVE") == (op == 11) && jump.Value("TGT") == (op == 12 ? 13 : 5));
        for (int s = 0; s < 4; ++s) {
            const bool z = s & 1, valid = s & 2;
            branch.Word("OP", op); branch.Set("Z", z); branch.Set("VALID", valid); branch.Settle();
            CHECK(branch.Read("BR") == (valid && (op == 9 || op == 10)));
            CHECK(branch.Read("TAKEN") == (valid && (z ? op == 9 : op == 10)));
        }
    }
}

TEST(ProcessorStackAndSingleLevelCallLink) {
    ChipTest stack("stack pointer"), link("return address register");
    stack.Reset(); link.Reset();
    stack.Set("PUSH", true); stack.Tick(); CHECK(stack.Value("SP") == 15);
    stack.Set("POP", true); stack.Tick(); CHECK(stack.Value("SP") == 15);
    stack.Set("PUSH", false); stack.Tick(); CHECK(stack.Value("SP") == 0);
    stack.Word("D", 6); stack.Set("LOAD", true); stack.Tick(); CHECK(stack.Value("SP") == 6);
    link.Word("PC", 6); link.Set("CALL", true); link.Tick(); CHECK(link.Value("RA") == 7);
    link.Word("PC", 15); link.Set("CALL", false); link.Tick(); CHECK(link.Value("RA") == 7);
    link.Set("CALL", true); link.Tick(); CHECK(link.Value("RA") == 0);
}

TEST(ProcessorMaskedInterruptsRetainRequestsAndExceptionsKeepFirstFault) {
    ChipTest irq("interrupt controller"), table("interrupt vector table"), fault("exception controller");
    irq.Reset(); fault.Reset();
    irq.Word("IRQ", 13); irq.Word("MASK", 8); irq.Tick();
    CHECK(!irq.Read("VALID") && irq.Value("P") == 13);
    irq.Set("IE", true); irq.Settle(); CHECK(irq.Read("VALID") && irq.Value("ID", 2) == 2);
    irq.Set("ACK", true); irq.Tick(); CHECK(irq.Value("P") == 13);
    irq.Word("IRQ", 0); irq.Tick(); CHECK(irq.Value("P") == 9 && irq.Value("ID", 2) == 0);
    irq.Word("MASK", 0); irq.Settle(); CHECK(irq.Value("ID", 2) == 3);
    irq.Tick(); CHECK(irq.Value("P") == 1);
    irq.Tick(); CHECK(!irq.Read("VALID"));
    for (int i = 0; i < 4; ++i) {
        table.Word("ID", i, 2); table.Settle();
        CHECK(table.Value("ADDR") == i + 12);
    }
    fault.Word("PC", 11); fault.Word("CODE", 2, 2); fault.Set("FAULT", true); fault.Tick();
    fault.Word("PC", 2); fault.Word("CODE", 3, 2); fault.Tick();
    CHECK(fault.Read("VALID") && fault.Value("EPC") == 11 && fault.Value("CAUSE", 2) == 2);
    fault.Set("ACK", true); fault.Tick();
    CHECK(fault.Read("VALID") && fault.Value("EPC") == 2 && fault.Value("CAUSE", 2) == 3);
    fault.Set("FAULT", false); fault.Tick(); CHECK(!fault.Read("VALID"));
}

TEST(ProcessorPipeHoldsKillsAndPriority) {
    ChipTest reg("pipeline register"), control("pipeline controller"), stall("stall controller"), flush("flush controller");
    reg.Reset(); reg.Byte(0x32); reg.Set("VALID", true); reg.Tick();
    reg.Byte(0x7f); reg.Set("STALL", true); reg.Tick();
    CHECK(reg.Read("V") && reg.Value("Q", 8) == 0x32);
    reg.Set("FLUSH", true); reg.Tick();
    CHECK(!reg.Read("V") && reg.Value("Q", 8) == 0);
    reg.Set("FLUSH", false); reg.Set("STALL", false); reg.Tick();
    CHECK(reg.Read("V") && reg.Value("Q", 8) == 0x7f);
    reg.Set("VALID", false); reg.Tick(); CHECK(!reg.Read("V") && reg.Value("Q", 8) == 0);
    for (int bits = 0; bits < 8; ++bits) {
        const bool wait = bits & 1, hazard = bits & 2, redirect = bits & 4;
        for (auto* b : {&control, &stall, &flush}) {
            b->Set("WAIT", wait); b->Set("HAZ", hazard); b->Set("REDIR", redirect); b->Settle();
        }
        const bool hold = !redirect && (wait || hazard);
        CHECK(control.Read("PCEN") == !hold);
        for (auto* b : {&control, &stall}) {
            CHECK(b->Read("IDHOLD") == hold && b->Read("EXHOLD") == (wait && !redirect));
        }
        for (auto* b : {&control, &flush}) {
            CHECK(b->Read("KILLID") == redirect && b->Read("KILLEX") == (redirect || (hazard && !wait)));
        }
    }
}

TEST(ProcessorDataHazardsAndYoungestMatchingProducer) {
    ChipTest hazard("hazard detection unit"), forward("forwarding unit");
    hazard.Word("RA", 0, 2); hazard.Word("RB", 3, 2);
    for (int bits = 0; bits < 64; ++bits) {
        const int rd = bits & 3;
        hazard.Word("RD", rd, 2); hazard.Set("USEA", bits & 4); hazard.Set("USEB", bits & 8);
        hazard.Set("VALID", bits & 16); hazard.Set("LOAD", bits & 32); hazard.Settle();
        CHECK(hazard.Read("HAZ") == ((bits & 48) == 48 && ((rd == 0 && (bits & 4)) || (rd == 3 && (bits & 8)))));
    }
    for (int bits = 0; bits < 256; ++bits) {
        const int rs = bits & 3, ex = (bits >> 2) & 3, wb = (bits >> 4) & 3;
        forward.Word("RS", rs, 2); forward.Word("EX", ex, 2); forward.Word("WB", wb, 2);
        forward.Set("EXWE", bits & 64); forward.Set("WBWE", bits & 128); forward.Settle();
        CHECK(forward.Value("SEL", 2) == ((rs == ex && (bits & 64)) ? 1 : (rs == wb && (bits & 128)) ? 2 : 0));
    }
}

TEST(ProcessorPredictionSaturatesAndBTBChecksItsTag) {
    ChipTest pred("branch predictor"), btb("branch target buffer");
    pred.Reset(); btb.Reset();
    pred.Set("TAKEN", true); pred.Tick();
    CHECK(pred.Value("STATE", 2) == 0);
    pred.Set("TRAIN", true);
    for (int expected : {1, 2, 3, 3}) {
        pred.Tick(); CHECK(pred.Value("STATE", 2) == expected && pred.Read("PRED") == (expected >= 2));
    }
    pred.Set("TAKEN", false);
    for (int expected : {2, 1, 0, 0}) {
        pred.Tick(); CHECK(pred.Value("STATE", 2) == expected && pred.Read("PRED") == (expected >= 2));
    }
    CHECK(!btb.Read("HIT"));
    btb.Set("WE", true);
    for (int address : {4, 5, 12}) {
        btb.Word("PC", address); btb.Word("WP", address); btb.Word("D", address ^ 9); btb.Tick();
        CHECK(btb.Read("HIT") && btb.Value("TGT") == (address ^ 9));
    }
    btb.Word("PC", 4); btb.Settle(); CHECK(!btb.Read("HIT") && btb.Value("TGT") == 0);
    btb.Word("PC", 5); btb.Settle(); CHECK(btb.Read("HIT") && btb.Value("TGT") == 12);
}

TEST(ProcessorSchedulerArbitrationAndTaggedWakeup) {
    ChipTest issue("instruction scheduler"), station("reservation station");
    for (int bits = 0; bits < 64; ++bits) {
        int available = (bits & 3) & ((bits >> 2) & 3);
        issue.Word("V", bits & 3, 2); issue.Word("READY", bits >> 2, 2);
        issue.Set("OLD1", bits & 16); issue.Set("BUSY", bits & 32); issue.Settle();
        if (available == 3) available = (bits & 16) ? 2 : 1;
        CHECK(issue.Value("ISSUE", 2) == ((bits & 32) ? 0 : available));
    }
    station.Reset();
    station.Set("PUSH", true); station.Word("TAG", 2, 2); station.Tick();
    CHECK(station.Read("FULL") && !station.Read("READY"));
    station.Set("PUSH", false); station.Set("SEND", true); station.Word("ID", 3, 2);
    station.Word("BUS", 7); station.Set("ISSUE", true); station.Tick();
    CHECK(station.Read("FULL") && !station.Read("READY"));
    station.Word("ID", 2, 2); station.Tick();
    CHECK(station.Read("READY") && station.Value() == 7);
    station.Set("PUSH", true); station.Set("RDY", true); station.Word("D", 11); station.Tick();
    CHECK(station.Read("READY") && station.Value() == 11);
    station.Set("PUSH", false); station.Tick(); CHECK(!station.Read("FULL") && !station.Read("READY"));
    station.Set("PUSH", true); station.Set("RDY", false); station.Word("BUS", 13); station.Tick();
    CHECK(station.Read("READY") && station.Value() == 13);
}

TEST(ProcessorReorderBufferRetiresInProgramOrderAndFlushesBothSlots) {
    ChipTest rob("reorder buffer");
    rob.Reset(); CHECK(!rob.Read("VALID") && !rob.Read("NEXT"));
    rob.Set("PUSH", true); rob.Tick(); CHECK(rob.Read("NEXT") && !rob.Read("HEAD"));
    rob.Tick(); CHECK(rob.Read("FULL") && !rob.Read("NEXT"));
    rob.Tick(); CHECK(rob.Read("FULL") && !rob.Read("NEXT"));
    rob.Set("PUSH", false); rob.Set("FINISH", true); rob.Set("TAG", true); rob.Word("D", 9); rob.Tick();
    rob.Set("POP", true); rob.Word("D", 2); rob.Tick();
    CHECK(!rob.Read("READY") && rob.Read("FULL") && !rob.Read("HEAD"));
    rob.Set("TAG", false); rob.Word("D", 4); rob.Tick();
    CHECK(rob.Read("READY") && rob.Value() == 4);
    rob.Set("FINISH", false); rob.Set("PUSH", true); rob.Tick();
    CHECK(rob.Read("FULL") && rob.Read("HEAD") && rob.Read("READY") && rob.Value() == 9);
    rob.Set("PUSH", false); rob.Tick();
    CHECK(rob.Read("VALID") && !rob.Read("READY") && !rob.Read("HEAD"));
    rob.Set("FLUSH", true); rob.Set("PUSH", true); rob.Tick();
    CHECK(!rob.Read("FULL") && !rob.Read("VALID") && !rob.Read("NEXT") && !rob.Read("READY"));
}

TEST(ProcessorRenameProtectsYoungerMappingAndFaultSuppressesCommit) {
    ChipTest rename("register renaming unit"), retire("instruction retirement unit");
    rename.Reset(); rename.Set("RENAME", true);
    for (int i = 0; i < 4; ++i) {
        rename.Word("RD", i, 2); rename.Word("TAG", 3 - i, 2); rename.Tick();
    }
    for (int i = 0; i < 4; ++i) {
        rename.Word("RS", i, 2); rename.Settle();
        CHECK(rename.Read("VALID") && rename.Value("MAP", 2) == 3 - i);
    }
    rename.Word("TAG", 2, 2); rename.Set("COMMIT", true); rename.Tick();
    rename.Set("RENAME", false); rename.Word("TAG", 0, 2); rename.Tick();
    CHECK(rename.Read("VALID") && rename.Value("MAP", 2) == 2);
    rename.Word("TAG", 2, 2); rename.Tick();
    CHECK(!rename.Read("VALID") && rename.Value("MAP", 2) == 0);
    for (int i = 0; i < 32; ++i) {
        retire.Set("VALID", i & 1); retire.Set("READY", i & 2); retire.Set("FAULT", i & 4);
        retire.Set("WAIT", i & 8); retire.Set("WE", i & 16); retire.Settle();
        const bool commit = (i & 15) == 3, fault = (i & 15) == 7;
        CHECK(retire.Read("COMMIT") == commit && retire.Read("POP") == commit);
        CHECK(retire.Read("WRITE") == (commit && (i & 16)));
        CHECK(retire.Read("TRAP") == fault && retire.Read("FLUSH") == fault);
    }
}

TEST(ProcessorTeachingCpuExecutesTheRomOneEdgeAtATime) {
    ChipTest cpu("teaching cpu");
    cpu.Reset();
    // Executed address and accumulator at each boundary, including the held HALT.
    constexpr std::array pc{0, 1, 2, 3, 4, 3, 4, 3, 4, 3, 4, 5, 6, 10, 11, 7, 8, 9, 9};
    constexpr std::array acc{0, 5, 8, 8, 6, 6, 4, 4, 2, 2, 0, 0, 8, 8, 9, 9, 9, 2, 2};
    for (std::size_t i = 0; i < pc.size(); ++i) {
        if (i > 0) cpu.Tick();
        CheckCPU(cpu, pc[i], acc[i]);
        CHECK(cpu.Read("TAKE") == ((pc[i] == 4 && acc[i] != 0) || pc[i] == 6 || pc[i] == 11));
    }
    cpu.Reset(); CheckCPU(cpu, 0, 0);
}

TEST(ProcessorTeachingCpuExternalBytesDriveTheSameDataPath) {
    ChipTest cpu("teaching cpu");
    cpu.Reset(); cpu.Set("EXT", true);
    auto execute = [&](int byte, int pc, int acc) {
        cpu.Byte(byte); cpu.Tick();
        CHECK(cpu.Value("PC") == pc && cpu.Value("A") == acc);
        CHECK(cpu.Value("OP") * 16 + cpu.Value("ARG") == byte);
    };
    execute(0x00, 1, 0);
    execute(0x1d, 2, 13);
    execute(0x46, 3, 4);
    execute(0x55, 4, 1);
    execute(0xdc, 5, 1);  // R3 = 1
    execute(0x72, 6, 1);
    execute(0x32, 7, 15);
    execute(0xed, 8, 14);
    execute(0xee, 9, 0);
    execute(0x92, 12, 0);
    execute(0xef, 13, 1);
    execute(0x80, 0, 1);
    execute(0x8f, 15, 1);
    execute(0xb5, 5, 1);
    execute(0xc0, 0, 1);
    execute(0x10, 1, 0);
    execute(0x62, 2, 1);
    execute(0xf0, 2, 1);
    execute(0x23, 3, 4);
    cpu.Reset(); execute(0x62, 1, 0);
}

TEST(ProcessorHandbookExerciseRunsOnAnIndependentPortableCopy) {
    // Only transfer the user's bundle to a fresh public runtime. No starter folder is supplied.
    Rig rig;
    rig.Game().GetPanel().SetNumberToolsVisible(false);
    const auto* example = FindExample("teaching cpu");
    CHECK(example);
    if (!example) return;
    rig.Game().ChooseCatalogEntry(rig.world, *example);
    rig.Run(60);
    const auto folder = SavesFolder("LogicSandbox").parent_path() / "cpu-copy";
    const auto save = SaveToLibrary(rig.world, rig.types, {}, "student cpu", folder);
    CHECK(save.ok);
    if (!save.ok) return;
    std::ifstream file(folder / "bundles" / "student cpu.json", std::ios::binary);
    std::ostringstream contents;
    contents << file.rdbuf();
    logic_circuit::Circuit copy;
    const auto loaded = copy.LoadBundle(contents.str());
    if (!loaded) std::fprintf(stderr, "Saved CPU import: %s\n", loaded.error.c_str());
    CHECK(static_cast<bool>(loaded));
    if (!loaded) return;
    using Kind = logic_circuit::EndpointKind;
    auto endpoint = [&](std::string_view name, Kind kind) {
        for (const auto& e : copy.Endpoints())
            if (e.kind == kind && e.label == name && e.chip.empty()) return e.id;
        std::fprintf(stderr, "Missing top-level pin %.*s\n", static_cast<int>(name.size()), name.data());
        CHECK(false);
        return logic_circuit::EndpointId{};
    };
    const auto pulse = [&](std::string_view key) {
        const auto pin = endpoint(key, Kind::Button);
        CHECK(copy.SetButtonHeld(pin, true));
        CHECK(copy.Step(120));
        CHECK(copy.SetButtonHeld(pin, false));
        CHECK(copy.Step(120));
    };
    const auto read = [&](std::string_view prefix) {
        int word = 0;
        for (int bit = 0; bit < 4; ++bit) {
            std::array<std::uint8_t, 1> value{};
            CHECK(copy.ReadSignals(endpoint(std::format("{}{}", prefix, bit), Kind::Indicator), value));
            if (value[0]) word |= 1 << bit;
        }
        return word;
    };
    CHECK(copy.Step());
    pulse("CLR");
    CHECK(copy.SetSwitch(endpoint("EXT", Kind::Switch), true));
    constexpr std::array bytes{0x14, 0x23, 0x72, 0x32, 0x62, 0xd8, 0xeb, 0xf0};
    constexpr std::array results{4, 7, 7, 5, 7, 7, 0, 0};
    for (int i = 0; i < 8; ++i) {
        for (int bit = 0; bit < 8; ++bit)
            CHECK(copy.SetSwitch(endpoint(std::format("D{}", bit), Kind::Switch), (bytes[i] & (1 << bit)) != 0));
        CHECK(copy.Step(120));
        pulse("CLK");
        CHECK(read("A") == results[i]);
        CHECK(read("PC") == (i == 7 ? 7 : i + 1));
    }
    CHECK(copy.SetSwitch(endpoint("EXT", Kind::Switch), false));
    pulse("CLR");
    CHECK(read("PC") == 0 && read("A") == 0);
    pulse("CLK");
    CHECK(read("PC") == 1 && read("A") == 5);
}

TEST(ProcessorPipelineLabDrainsHoldsAndRedirects) {
    ChipTest lab("pipeline lab");
    lab.Reset();
    auto check = [&](int pc, int id, int ex) {
        CHECK(lab.Value("PC") == pc);
        CHECK(lab.Read("IV") == (id >= 0) && lab.Read("EV") == (ex >= 0));
        CHECK(lab.Value("ID") == (id < 0 ? 0 : id) && lab.Value("EX") == (ex < 0 ? 0 : ex));
    };
    check(0, -1, -1);
    lab.Tick(); check(1, 1, -1);
    lab.Tick(); check(2, 2, 1);
    lab.Set("WAIT", true); lab.Tick(); check(2, 2, 1);
    lab.Set("HAZ", true); lab.Tick(); check(2, 2, 1);
    lab.Set("WAIT", false); lab.Tick(); check(2, 2, -1);
    lab.Set("HAZ", false); lab.Tick(); check(3, 7, 2);
    lab.Set("WAIT", true); lab.Set("REDIR", true); lab.Word("TGT", 6); lab.Tick(); check(6, -1, -1);
    lab.Set("WAIT", false); lab.Set("REDIR", false); lab.Tick(); check(7, 11, -1);
}

TEST(ProcessorAdvancedTopicsSearchAndRealClockButtons) {
    Rig rig;
    rig.Game().GetPanel().SetNumberToolsVisible(false);
    rig.Game().OpenCatalog(CatalogPage::Advanced);
    auto& browser = rig.Game().Catalog();
    constexpr std::array counts{85, 8, 8, 8, 11, 13, 2};
    const auto click = [&](pxRect r) { rig.Click({r.x + r.width / 2, r.y + r.height / 2}); };
    for (std::size_t topic = 0; topic < counts.size(); ++topic) {
        const auto box = browser.TopicRect(topic);
        CHECK(box.has_value());
        if (box) click(*box);
        CHECK(browser.Matches() == static_cast<std::size_t>(counts[topic]));
    }
    rig.Press(Key::Delete); CHECK(browser.Matches() == 85);
    click(browser.TabRect(CatalogPage::Examples));
    for (const auto ch : std::string("4-bit cpu")) rig.input.AddTextInput(static_cast<char32_t>(ch));
    rig.Frame();
    CHECK(browser.Matches() == 1);
    rig.Press(Key::Enter); rig.Run(90);
    const auto lesson = rig.Game().Lesson();
    CHECK(lesson && lesson == FindExample("teaching cpu"));
    if (!lesson) return;
    const auto press = [&](std::string_view name) {
        pixie::Entity button;
        rig.world.Each<const Piece>([&](pixie::Entity e, const Piece& p) {
            if (!e.Has<Inside>() && p.kind == K::Button && p.label == name) button = e;
        });
        CHECK(button);
        if (button) rig.Click(rig.Screen(button.Get<pixie::Transform2D>().position));
        rig.Run(90);
    };
    auto instruction = [&] { return ReadLesson(rig.world, *lesson).rows.at(2).second; };
    CHECK(instruction() == "LDI 5");
    press("CLK"); CHECK(instruction() == "ADDI 3");
    press("CLK"); CHECK(instruction() == "ST [1]");
    press("CLK"); press("CLK"); CHECK(instruction() == "JNZ -2");
    press("CLR"); CHECK(instruction() == "LDI 5");
}
