#pragma once

#include <array>
#include <stack>
#include <random>
#include "LoggerSinks.h"

class Chip8
{
public:
    template <typename T, std::size_t N>
    using Array = std::array<T, N>;
    template <typename T>
    using Stack = std::stack<T>;
    typedef unsigned short OpCode;
    typedef unsigned short IdxR;
    typedef unsigned short PC;
    typedef unsigned char Key;
    typedef unsigned char Byte;
    typedef unsigned char UChar;
    typedef unsigned short UShort;
    typedef unsigned int UInt;
    typedef unsigned long long ULongLong;

    constexpr static std::size_t MEMORY_SIZE = 4096; // 4K memory
    constexpr static std::size_t NUM_REGISTERS = 16; // V0 to VF (16 8-bit registers)
    constexpr static std::size_t GFX_WIDTH = 64; // Graphics
    constexpr static std::size_t GFX_HEIGHT = 32; // Graphics
    constexpr static std::size_t KEY_SIZE = 16; // Keypad (16 keys)
    constexpr static std::size_t FONTSET_BYTES_PER_CHAR = 5; // Fontset (each character is 5 bytes)
    constexpr static std::size_t PROGRAM_START_ADDRESS = 0x200; // Fontset size (16 characters, each 5 bytes)

    //using Renderer = std::function<void(const Array<Byte, GFX_WIDTH * GFX_HEIGHT>& gfx)>;

    enum ErrorCode {
        SUCCESS = 0,
        UNKNOWN_OPCODE,
        MEMORY_OUT_OF_BOUNDS,
        STACK_OVERFLOW,
        STACK_UNDERFLOW,
        FILE_NOT_FOUND,
        INVALID_FILE_FORMAT,
        KEYBOARD_ERROR,
        GRAPHICS_ERROR,
        TIMER_ERROR,
        SOUND_ERROR
    };

    constexpr static std::array<Byte, 80> FONTSET =
    {
        0xF0, 0x90, 0x90, 0x90, 0xF0, // 0
        0x20, 0x60, 0x20, 0x20, 0x70, // 1
        0xF0, 0x10, 0xF0, 0x80, 0xF0, // 2
        0xF0, 0x10, 0xF0, 0x10, 0xF0, // 3
        0x90, 0x90, 0xF0, 0x10, 0x10, // 4
        0xF0, 0x80, 0xF0, 0x10, 0xF0, // 5
        0xF0, 0x80, 0xF0, 0x90, 0xF0, // 6
        0xF0, 0x10, 0x20, 0x40, 0x40, // 7
        0xF0, 0x90, 0xF0, 0x90, 0xF0, // 8
        0xF0, 0x90, 0xF0, 0x10, 0xF0, // 9
        0xF0, 0x90, 0xF0, 0x90, 0x90, // A
        0xE0, 0x90, 0xE0, 0x90, 0xE0, // B
        0xF0, 0x80, 0x80, 0x80, 0xF0, // C
        0xE0, 0x90, 0x90, 0x90, 0xE0, // D
        0xF0, 0x80, 0xF0, 0x80, 0xF0, // E
        0xF0, 0x80, 0xF0, 0x80, 0x80  // F 
    };

private:
    CreateLoggerSinks(sinks, "Chip8");
    Logger logger{ "Chip8", sinks };

    Array<Byte, MEMORY_SIZE> memory; // main memory
    Array<Byte, NUM_REGISTERS> registers; // cpu registers
    IdxR idxr{ 0 }; // Index Register, 变址寄存器
    OpCode ir{ 0 }; // Instruction Register, 指令寄存器
    PC pc{ PROGRAM_START_ADDRESS }; // Program Counter, 程序计数器
    Stack<PC> stack; // Stack for subroutine calls
    Array<Byte, GFX_WIDTH * GFX_HEIGHT> gfx; // Graphics
    bool drawFlag{ false }; // Flag to indicate if we need to redraw the screen
    Array<Key, KEY_SIZE> keys; // Keypad state
    Byte delayTimer{ 0 }; // Delay timer
    Byte soundTimer{ 0 }; // Sound timer

    std::vector<char> app;

    struct OpCodeData {
        OpCode opcode{ 0 };
        OpCode ir{ 0 };
        Byte n{ 0 };
        Byte nn{ 0 };
        UShort nnn{ 0 };
        Byte vx{ 0 };
        Byte vy{ 0 };
    };

    const std::unordered_map<OpCode, std::function<ErrorCode(const OpCodeData& opd)>> irMap{
        { 0x0000, [this](const OpCodeData& opd) {
            if (opd.nn == 0xE0)
            {
                gfx.fill(0); // Clear the display
                drawFlag = true; // Set draw flag to indicate we need to redraw the screen
                pc += 2; // Move to the next instruction
                logger.debug("Cleared the display.");
            }
            else if (opd.nn == 0xEE)
            {
                if (stack.empty())
                {
                    logger.debug("Returned from address {:#X}, but stack is empty!", pc);
                    return STACK_UNDERFLOW; // Stack underflow
                }
                logger.debug("Returned from subroutine {:#X} to address {:#X}.", pc, stack.top());
                pc = stack.top();
                stack.pop(); // Return from subroutine
            }
            else
            {
                logger.warning("Unknown opcode: {:#X}", opd.opcode);
                pc += 2; // Move to the next instruction to prevent infinite loop on unknown opcode
            }
            return SUCCESS;
        }},
        { 0x1000, [this](const OpCodeData& opd) {
            // jump to nnn
            pc = opd.nnn;
            logger.debug("Jump to address {:#X}.", pc);
            return SUCCESS;
        }},
        { 0x2000, [this](const OpCodeData& opd) {
            // call a subroutine at nnn
            stack.push(pc + 2); // Push current address to stack
            pc = opd.nnn; // Jump to subroutine
            logger.debug("Call subroutine at address {:#X}.", pc);
            return SUCCESS;
        }},
        { 0x3000, [this](const OpCodeData& opd) {
            // if vx != nn then exec, else skip next instruction
            logger.debug("Skip next instruction if (vx == nn), vx: {:#X}, registers[vx]: {}, nn: {}", opd.vx, registers[opd.vx], opd.nn);
            if (registers[opd.vx] != opd.nn)
                pc += 2;
            else
                pc += 4; // skip next instruction
            return SUCCESS;
        }},
        { 0x4000, [this](const OpCodeData& opd) {
            // if vx == nn then exec, else skip next instruction
            logger.debug("Skip next instruction if (vx != nn), vx: {:#X}, registers[vx]: {}, nn: {}", opd.vx, registers[opd.vx], opd.nn);
            if (registers[opd.vx] == opd.nn)
                pc += 2;
            else
                pc += 4; // skip next instruction
            return SUCCESS;
        }},
        { 0x5000, [this](const OpCodeData& opd) {
            // if vx != vy then exec, else skip next instruction
            logger.debug("Skip next instruction if (vx == vy), vx: {:#X}, registers[vx]: {}, vy: {:#X}, registers[vy]: {}", opd.vx, registers[opd.vx], opd.vy, registers[opd.vy]);
            if (registers[opd.vx] != registers[opd.vy])
                pc += 2;
            else
                pc += 4; // skip next instruction
            return SUCCESS;
        }},
        { 0x6000, [this](const OpCodeData& opd) {
            registers[opd.vx] = opd.nn; // Set vx to nn
            pc += 2;
            logger.debug("Set vx to nn, vx: {:#X}, nn: {}.", opd.vx, registers[opd.vx], opd.nn);
            return SUCCESS;
        }},
        { 0x7000, [this](const OpCodeData& opd) {
            registers[opd.vx] += opd.nn; // Add nn to vx
            pc += 2;
            logger.debug("Add nn to vx, vx: {:#X}, registers[vx]: {}, nn: {}.", opd.vx, registers[opd.vx], opd.nn);
            return SUCCESS;
        }},
        { 0x8000, [this](const OpCodeData& opd) {
            ErrorCode err = SUCCESS;
            switch (opd.n)
            {
            case 0x0:
                registers[opd.vx] = registers[opd.vy]; // Set vx to vy
                logger.debug("Set vx to vy, vx: {:#X}, registers[vx]: {}, vy: {:#X}, registers[vy]: {}.", opd.vx, registers[opd.vx], opd.vy, registers[opd.vy]);
                break;
            case 0x1:
                registers[opd.vx] |= registers[opd.vy]; // Set vx to vx OR vy
                logger.debug("Set vx to vx OR vy, vx: {:#X}, registers[vx]: {}, vy: {:#X}, registers[vy]: {}.", opd.vx, registers[opd.vx], opd.vy, registers[opd.vy]);
                break;
            case 0x2:
                registers[opd.vx] &= registers[opd.vy]; // Set vx to vx AND vy
                logger.debug("Set vx to vx AND vy, vx: {:#X}, registers[vx]: {}, vy: {:#X}, registers[vy]: {}.", opd.vx, registers[opd.vx], opd.vy, registers[opd.vy]);
                break;
            case 0x3:
                registers[opd.vx] ^= registers[opd.vy]; // Set vx to vx XOR vy
                logger.debug("Set vx to vx XOR vy, vx: {:#X}, registers[vx]: {}, vy: {:#X}, registers[vy]: {}.", opd.vx, registers[opd.vx], opd.vy, registers[opd.vy]);
                break;
            case 0x4:
            {
                UInt sum = registers[opd.vx] + registers[opd.vy];
                registers[opd.vx] = sum & 0xFF; // Set vx to vx + vy
                registers[0xF] = (sum > 0xFF) ? 1 : 0; // Set VF to 1 if there's a carry, else 0
                logger.debug("Set vx to vx + vy, vx: {:#X}, registers[vx]: {}, vy: {:#X}, registers[vy]: {}, carry: {}.", opd.vx, registers[opd.vx], opd.vy, registers[opd.vy], registers[0xF]);
            }
                break;
            case 0x5:
            {
                registers[opd.vx] = registers[opd.vx] - registers[opd.vy]; // Set vx to vx - vy
                registers[0xF] = (registers[opd.vx] >= registers[opd.vy]) ? 1 : 0; // Set VF to 0 if there's a borrow, else 1
                logger.debug("Set vx to vx - vy, vx: {:#X}, registers[vx]: {}, vy: {:#X}, registers[vy]: {}, borrow: {}.", opd.vx, registers[opd.vx], opd.vy, registers[opd.vy], registers[0xF]);
            }
                break;
            case 0x6:
            {
                registers[0xF] = registers[opd.vx] & 0x1; // Set VF to the least significant bit of vx
                registers[opd.vx] >>= 1; // Set vx to vx SHR 1
                logger.debug("Set vx to vx SHR 1, vx: {:#X}, registers[vx]: {}, VF (LSB of vx): {}.", opd.vx, registers[opd.vx], registers[0xF]);
            }
            break;
            case 0x7:
            {
                registers[opd.vx] = registers[opd.vy] - registers[opd.vx]; // Set vx to vy - vx
                registers[0xF] = (registers[opd.vy] >= registers[opd.vx]) ? 1 : 0; // Set VF to 0 if there's a borrow, else 1
                logger.debug("Set vx to vy - vx, vx: {:#X}, registers[vx]: {}, vy: {:#X}, registers[vy]: {}, borrow: {}.", opd.vx, registers[opd.vx], opd.vy, registers[opd.vy], registers[0xF]);
            }
                break;
            case 0xE:
            {
                registers[0xF] = (registers[opd.vx] >> 7) & 0x1; // Set VF to the most significant bit of vx
                registers[opd.vx] <<= 1; // Set vx to vx SHL 1
                logger.debug("Set vx to vx SHL 1, vx: {:#X}, registers[vx]: {}, VF (MSB of vx): {}.", opd.vx, registers[opd.vx], registers[0xF]);
            }
                break;
            default:
                logger.warning("Unknown opcode: {:#X}", opd.opcode);
            }
            pc += 2;
            return err;
        }},
        { 0x9000, [this](const OpCodeData& opd) {
            // if vx == vy then exec, else skip next instruction
            logger.debug("Skip next instruction if (vx != vy), vx: {:#X}, registers[vx]: {}, vy: {:#X}, registers[vy]: {}", opd.vx, registers[opd.vx], opd.vy, registers[opd.vy]);
            if (registers[opd.vx] == registers[opd.vy])
                pc += 2;
            else
                pc += 4; // skip next instruction
            return SUCCESS;
        }},
        { 0xA000, [this](const OpCodeData& opd) {
            // Set index register to nnn
            idxr = opd.nnn;
            pc += 2;
            logger.debug("Set index register to {:#X}.", idxr);
            return SUCCESS;
        }},
        { 0xB000, [this](const OpCodeData& opd) {
            pc = registers[0] + opd.nnn; // Jump to address nnn + V0
            logger.debug("Jump to address {:#X} (nnn + V0).", pc);
            return SUCCESS;
        }},
        { 0xC000, [this](const OpCodeData& opd) {
            registers[opd.vx] = generateRandomNumber() & opd.nn; // Set vx to a random number between [0, 255] AND nn
            pc += 2;
            logger.debug("Set vx to random number AND nn, vx: {:#X}, nn: {:#X}.", registers[opd.vx], opd.nn);
            return SUCCESS;
        }},
        { 0xD000, [this](const OpCodeData& opd) {
            // draw a sprite at coordinate (vx, vy) that has a width of 8 pixels and a height of n pixels.
            // Each row of 8 pixels is read as bit-coded starting from memory location I;
            // I value doesn't change after the execution of this instruction.
            // As described above, VF is set to 1 if any screen pixels are flipped from set to unset when the sprite is drawn,
            // and to 0 if that doesn't happen
            registers[0xF] = 0;
            Byte pixel = 0;
            for (int y = 0; y < opd.n; ++y)
            {
                pixel = memory[idxr + y];
                for (int x = 0; x < 8; ++x)
                {
                    Byte* curPixelBit = &gfx[((registers[opd.vy] + y) % GFX_HEIGHT) * GFX_WIDTH + (x + registers[opd.vx]) % GFX_WIDTH];
                    if (*curPixelBit & ((pixel >> (7 - x)) & 0x1)) // Check if the current pixel is set in the sprite
                        registers[0xF] = 1;
                    *curPixelBit = *curPixelBit ^ ((pixel >> (7 - x)) & 0x1);
                }
            }
            
            //unsigned row = registers[opd.vy], col = registers[opd.vx];
            //unsigned byte_index;
            //unsigned bit_index;
            //for (byte_index = 0; byte_index < opd.n; byte_index++) {
            //    uint8_t byte = memory[idxr + byte_index];
            //    for (bit_index = 0; bit_index < 8; bit_index++) {
            //        // the value of the bit in the sprite
            //        uint8_t bit = (byte >> bit_index) & 0x1;
            //        // the value of the current pixel on the screen
            //        uint8_t* pixelp = &gfx[(row + byte_index) % GFX_HEIGHT * GFX_WIDTH + (col + (7 - bit_index)) % GFX_WIDTH];
            //        // if drawing to the screen would cause any pixel to be erased,
            //        // set the collision flag to 1
            //        if (bit == 1 && *pixelp == 1) registers[0xF] = 1;
            //        // draw this pixel by XOR
            //        *pixelp = *pixelp ^ bit;
            //    }
            //}

            pc += 2;
            drawFlag = true; // Set draw flag to indicate we need to redraw the screen
            logger.debug("Draw sprite at coordinate (vx, vy), vx: {:#X}, vy: {:#X}, n: {}, idxr: {:#X}.", opd.vx, opd.vy, opd.n, idxr);
            return SUCCESS;
        }},
        { 0xE000, [this](const OpCodeData& opd) {
            if (opd.nn == 0x9E) // if key stored in vx is not pressed then
            {
                if (keys[registers[opd.vx]])
                    pc += 4; // skip next instruction
                else
                    pc += 2;
                logger.debug("Skip next instruction if key stored in vx is pressed, vx: {:#X}, registers[vx]: {}.", opd.vx, registers[opd.vx]);
            }
            else if (opd.nn == 0xA1) // if key stored in vx is pressed then
            {
                if (!keys[registers[opd.vx]])
                    pc += 4; // skip next instruction
                else
                    pc += 2;
                logger.debug("Skip next instruction if key stored in vx is not pressed, vx: {:#X}, registers[vx]: {}.", opd.vx, registers[opd.vx]);
            }
            else
            {
                logger.warning("Unknown opcode: {:#X}", opd.opcode);
                pc += 2; // Move to the next instruction to prevent infinite loop on unknown opcode
            }
            return SUCCESS;
        }},
        { 0xF000, [this](const OpCodeData& opd) {
            switch (opd.nn)
            {
            case 0x07:
                registers[opd.vx] = delayTimer; // Set vx to the value of the delay timer
                pc += 2;
                logger.debug("Set vx to the value of the delay timer, vx: {:#X}, delayTimer: {}.", opd.vx, delayTimer);
                break;
            case 0x0A:
            {
                bool isAnyKeyPressed = false;
                auto key = getKeyPress(isAnyKeyPressed);
                if (isAnyKeyPressed)
                {
                    registers[opd.vx] = key; // Wait for a key press and store the value of the key in vx
                    pc += 2;
                    logger.debug("Wait for a key press and store the value of the key in vx, vx: {:#X}, key: {}.", opd.vx, registers[opd.vx]);
                    keys[key] = 0; // Reset the key state after processing the key press
                }
                //registers[opd.vx] = waitKeyPress(); // Wait for a key press and store the value of the key in vx
                //pc += 2;
                //logger.debug("Wait for a key press and store the value of the key in vx, vx: {:#X}, key: {}.", opd.vx, registers[opd.vx]);
            }
                break;
            case 0x15:
                delayTimer = registers[opd.vx]; // Set the delay timer to vx
                pc += 2;
                logger.debug("Set the delay timer to vx, delayTimer: {}, vx: {:#X}.", delayTimer, opd.vx);
                break;
            case 0x18:
                soundTimer = registers[opd.vx]; // Set the sound timer to vx
                pc += 2;
                logger.debug("Set the sound timer to vx, soundTimer: {}, vx: {:#X}.", soundTimer, opd.vx);
                break;
            case 0x1E:
                registers[0xF] = ((int)idxr + registers[opd.vx] > 0xFFF) ? 1 : 0; // Set VF to 1 if there's a range overflow (idxr > 0xFFF), else 0
                idxr += registers[opd.vx]; // Add vx to index register
                pc += 2;
                logger.debug("Add vx to index register, idxr: {:#X}, vx: {:#X}.", idxr, opd.vx);
                break;
            case 0x29:
                idxr = registers[opd.vx] * FONTSET_BYTES_PER_CHAR; // Set index register to the location of the sprite for the character in vx. Characters 0-F (in hexadecimal) are represented by a 4x5 font.
                pc += 2;
                logger.debug("Set index register to the location of the sprite for the character in vx, idxr: {:#X}, vx: {:#X}.", idxr, opd.vx);
                break;
            case 0x33:
                // Store the binary-coded decimal representation of vx, with the most significant of three digits at the address in index register, the middle digit at index register plus 1, and the least significant digit at index register plus 2.
                memory[idxr] = (registers[opd.vx] % 1000) / 100; // Hundred's digit
                memory[idxr + 1] = (registers[opd.vx] % 100) / 10; // Ten's digit
                memory[idxr + 2] = (registers[opd.vx] % 10) / 1; // One's digit
                pc += 2;
                logger.debug("Store the binary-coded decimal representation of vx in memory, vx: {:#X}, memory[idxr]: {}, memory[idxr + 1]: {}, memory[idxr + 2]: {}.", opd.vx, memory[idxr], memory[idxr + 1], memory[idxr + 2]);
                break;
            case 0x55:
                for (int i = 0; i <= opd.vx; ++i)
                    memory[idxr + i] = registers[i]; // Store registers V0 through Vx in memory starting at index register
                idxr += opd.vx + 1; // On the original RCA 1802 version, when the operation is done, I = I + X + 1.
                pc += 2;
                logger.debug("Store registers V0 through Vx in memory starting at index register, idxr: {:#X}, vx: {:#X}.", idxr, opd.vx);
                break;
            case 0x65:
                for (int i = 0; i <= opd.vx; ++i)
                    registers[i] = memory[idxr + i]; // Read registers V0 through Vx from memory starting at index register
                idxr += opd.vx + 1; // On the original RCA 1802 version, when the operation is done, I = I + X + 1.
                pc += 2;
                logger.debug("Read registers V0 through Vx from memory starting at index register, idxr: {:#X}, vx: {:#X}.", idxr, opd.vx);
                break;
            default:
                logger.warning("Unknown opcode: {:#X}", opd.opcode);
                pc += 2;
            }
            return SUCCESS;
        }},
    };

public:
    Chip8() {
        memory.fill(0);
        registers.fill(0);
        gfx.fill(0);
        keys.fill(0);
    }
    bool init();
    bool loadApp(std::string appPath);
    ErrorCode emulateCycle();
    void setKeyPress(int index, bool pressed);
    void tick(bool& beep);
    bool shouldDraw() const { return drawFlag; }
    void draw(std::function<void(const Array<Byte, GFX_WIDTH* GFX_HEIGHT>& gfx)> renderer);

    // debug
    void logKeyStates();
private:
private:
    bool fetchOpcode(OpCode& opcode);
    OpCodeData decodeOpcode(OpCode opcode);
    ErrorCode executeOpcode(const OpCodeData& opcode);
    std::random_device randDev;
    std::mt19937 randGen{ randDev() };
    std::uniform_int_distribution<int> randDist{ 0, 255 };
    Byte generateRandomNumber();
    Byte getKeyPress(bool& isAnyKeyPress);
    Byte waitKeyPress();
};

