#include "Chip8.h"

#include <unordered_map>
#include <functional>
#include <fstream>


bool Chip8::init()
{
    memory.fill(0);
    registers.fill(0);
    gfx.fill(0);
    ir = 0;
    pc = PROGRAM_START_ADDRESS;
    drawFlag = false;
    keys.fill(0);
    std::copy(FONTSET.begin(), FONTSET.end(), memory.begin());
    return true;
}

bool Chip8::loadApp(std::string appPath)
{
    std::ifstream appFile(appPath, std::ios::binary | std::ios::in | std::ios::ate); // ios::ate打开并跳转到文件末尾以获取文件大小
    if (!appFile.is_open())
    {
        logger.error("Failed to open file: {}", appPath);
        return false; // Failed to open file
    }
    // 获取文件大小
    std::streamsize size = appFile.tellg();
    appFile.seekg(0, std::ios::beg);
    app.resize(size);
    // 创建缓冲区并读取整个文件
    appFile.read(app.data(), size);
    // 将应用程序加载到内存中，从0x200地址开始
    std::copy(app.begin(), app.end(), memory.begin() + 0x200);
    return true;
}

Chip8::ErrorCode Chip8::emulateCycle()
{
    if (!fetchOpcode(ir))
        return MEMORY_OUT_OF_BOUNDS; // Failed to fetch opcode
    logger.debug("Fetched opcode: {:#X} at pc: {:#X}", ir, pc);
    auto decodedOpCode = decodeOpcode(ir);// Decode opcode
    return executeOpcode(decodedOpCode); // Execute opcode
}

void Chip8::setKeyPress(int index, bool pressed)
{
    if (index >= 0 && index < KEY_SIZE)
        keys[index] = pressed;
}

void Chip8::tick(bool& beep)
{
    beep = false;
    if (delayTimer > 0)
        --delayTimer;
    if (soundTimer > 0)
    {
        --soundTimer;
        if (soundTimer == 0)
            beep = true; // Sound timer reached zero, trigger beep
    }
}

void Chip8::draw(std::function<void(const Array<Byte, GFX_WIDTH* GFX_HEIGHT>&)> renderer)
{
    renderer(gfx);
    drawFlag = false;
}

void Chip8::logKeyStates()
{
    logger.info("--------------------------------");
    logger.info("Key states: ");
    logger.info("0 1 2 3 4 5 6 7 8 9 A B C D E F");
    logger.info("{} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {}",
        keys[0], keys[1], keys[2], keys[3], keys[4], keys[5], keys[6], keys[7],
        keys[8], keys[9], keys[10], keys[11], keys[12], keys[13], keys[14], keys[15]);
    logger.info("--------------------------------");
}

bool Chip8::fetchOpcode(OpCode& opcode)
{
    // Fetch opcode
    if (pc >= MEMORY_SIZE - 1)
        return false; // Out of memory bounds
    opcode = (memory[pc] << 8) | memory[pc + 1];
    return true;
}

Chip8::OpCodeData Chip8::decodeOpcode(OpCode opcode)
{
    /*
    N is a number between 0 and 15.
    NN is a number between 0 and 255.
    NNN is an address between 0 and 4095.
    vx and vy are registers (0 - F).
    i is the memory index register.
    */
    OpCode ir = opcode & 0xF000;
    Byte n = opcode & 0x000F;
    Byte nn = opcode & 0x00FF;
    UShort nnn = opcode & 0x0FFF;
    Byte vx = (opcode >> 8) & 0xF;
    Byte vy = (opcode >> 4) & 0xF;
    return { opcode, ir, n, nn, nnn, vx, vy };
}

Chip8::ErrorCode Chip8::executeOpcode(const OpCodeData& opcode)
{
    auto it = irMap.find(opcode.ir);
    if (it == irMap.end())
        return UNKNOWN_OPCODE; // Opcode not found
    return it->second(opcode); // Execute the opcode function
}

Chip8::Byte Chip8::generateRandomNumber()
{
    return (Byte)randDist(randGen);
}

Chip8::Byte Chip8::getKeyPress(bool& isAnyKeyPress)
{
    isAnyKeyPress = false;
    for (ULongLong i = 0; i < KEY_SIZE; ++i)
    {
        if (keys[i])
        {
            isAnyKeyPress = true;
            return i;
        }
    }
    return -1;
}

Chip8::Byte Chip8::waitKeyPress()
{
    while (true)
    {
        bool b = false;
        auto k = getKeyPress(b);
        if (b) return k;
    }
}
