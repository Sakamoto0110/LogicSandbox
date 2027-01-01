#pragma once

#include <string_view>

// Keep the experiment beside the live readings so a player can start without opening the handbook.
inline std::string_view ProcessorHint(std::string_view name) {
    struct Hint { std::string_view circuit, experiment; };
    static constexpr Hint hints[] = {
        {"program counter", "Set D to 6. Pulse CLK\nwith EN low, then\nagain with EN high."},
        {"pc incrementer", "Set PC to 15. Look\nfor WRAP and a\nzero next address."},
        {"next pc selector", "Use SEQ 5 and TGT 12.\nFlip TAKE to change\nthe address source."},
        {"instruction memory", "Read PC 0, 4 and 9.\nLook for LDI, JNZ\nand HALT in order."},
        {"instruction register", "Clock D with EN high.\nLower EN and edit D.\nDoes I change?"},
        {"instruction fetch unit", "Pulse CLK to advance.\nTry REDIR with TGT 6.\nWhich byte appears?"},
        {"instruction buffer", "Clock PUSH twice.\nAdd POP on the next\nedge to replace Q."},
        {"instruction queue", "Push two bytes.\nDrop PUSH, then pop.\nRead the new head."},
        {"instruction decoder", "Start with ADDI 3.\nSet I to hex 71. Does\nthe RAM write rise?"},
        {"opcode decoder", "Set OP to 10. Which\none of the sixteen\nlines rises?"},
        {"function decoder", "Set OP to 14. Vary F\nto try ADD, SUB,\nAND and XOR."},
        {"instruction field extractor", "Try hex E6. Look for\nR = 1 and F = 2 on\nthe same four bits."},
        {"operand decoder", "Compare hex 71 and\nE4. Which selects a\nregister instead?"},
        {"immediate generator", "Set ARG to 14.\nFlip SIGN and read\nthe four high bits."},
        {"addressing mode decoder", "Try OP 8, 10 and 12.\nWatch ABS, REL and\nLINK in turn."},
        {"register address decoder", "Set R to 2. Flip EN.\nOnly SEL2 should\nfollow the enable."},
        {"control unit", "Try STALL. Check WA\nand PCEN together.\nOP 15 halts the CPU."},
        {"control signal generator", "Set OP to 6. W = 3\nturns on both RAM\nread and A write."},
        {"control word register", "Load 96 with EN high.\nLower EN. Change D\nand clock to hold."},
        {"instruction sequencer", "Step with CLK.\nRaise HOLD during\ndecode. Step again."},
        {"microcode rom", "Read row 4. TEST\nqualifies a branch.\nRow 7 loops."},
        {"microinstruction register", "Capture all fields\nwith EN high. Check\nthe next address."},
        {"microprogram counter", "Load 7 with EN high.\nLower LOAD and\nclock to wrap to 0."},
        {"microcode sequencer", "Clock to U = 4.\nFlip Z and watch\nNEXT before CLK."},
        {"status register", "Write D = 15 with\nMASK = 5. Check\nwhich bits change."},
        {"flags register", "Clock Z and C high\nwith WE on. Turn WE\noff and change Z."},
        {"condition evaluator", "Set SEL to 7.\nFlip N, then V. PASS\ncompares the two."},
        {"branch controller", "OP 10 tests nonzero.\nFlip Z. Does BR stay\nhigh on both paths?"},
        {"branch target generator", "Set PC = 4, OFF = 14.\nThe target is 5 - 2.\nRead TGT = 3."},
        {"jump controller", "OP 11 saves a link.\nTry OP 12 to use\nthe RA input."},
        {"stack pointer", "Push from zero.\nAdd POP and clock.\nDoes SP stay at 15?"},
        {"return address register", "Set PC = 6. Pulse\nCLK with CALL high.\nLook for RA = 7."},
        {"interrupt controller", "Clock IRQ 3 and 0.\nMask line 3. Which\nrequest wins now?"},
        {"exception controller", "Clock FAULT twice\nwith different PCs.\nACK releases EPC."},
        {"interrupt vector table", "Try every ID. Which\naddress bits stay\nhigh in all rows?"},
        {"pipeline register", "Clock a valid byte.\nRaise STALL and\nFLUSH. Check V."},
        {"pipeline controller", "Raise HAZ, then WAIT,\nthen REDIR. Which\ncontrol wins?"},
        {"hazard detection unit", "RD matches RA.\nFlip USEA and see\nif HAZ still rises."},
        {"forwarding unit", "Match both writers\nto RS. Enable both.\nSEL = 1 favors EX."},
        {"stall controller", "Compare HAZ with\nWAIT. Which also\nholds execute?"},
        {"flush controller", "Raise HAZ. Add WAIT\nto block a bubble.\nREDIR clears both."},
        {"branch predictor", "Clock three taken\noutcomes. Lower\nTAKEN and step."},
        {"branch target buffer", "Write WP 4, then 12.\nRead PC 4 to check\nfor a tag miss."},
        {"instruction scheduler", "Set V and READY to 3.\nFlip OLD1 to choose\nthe older slot."},
        {"reservation station", "Push TAG 2, RDY off.\nDrop PUSH. SEND\nBUS with ID 2."},
        {"reorder buffer", "Push twice. Finish\ntag 1 before tag 0.\nWatch READY."},
        {"register renaming unit", "Rename RD twice.\nCommit the old tag.\nCheck the new map."},
        {"instruction retirement unit", "Raise VALID, READY\nand WE. Add FAULT\nto block WRITE."},
    };
    for (const auto& hint : hints) if (hint.circuit == name) return hint.experiment;
    return {};
}
