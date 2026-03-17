#include "Chip8.h"
#include <chrono>
#include <thread>
#include <Windows.h>
#include <conio.h>
#include "SDLUtils/SDLApp.h"

// https://github.com/dmatlack/chip8

#include "LoggerSinks.h"



class Chip8App {
public:
    constexpr static size_t CLOCK_SPEED = 60; // 60Hz
    constexpr static size_t CLOCK_CYCLE_DURATION = ((1000.0 / (CLOCK_SPEED)) + 0.5); // Duration of each cycle in milliseconds

    constexpr static size_t WINDOW_SCALE = 25; // Scale factor for the window size (each Chip8 pixel will be scaled by this factor)

    static int keyMap(unsigned char k) {
        switch (k)
        {
        case '1': return 0x1;
        case '2': return 0x2;
        case '3': return 0x3;
        case '4': return 0xc;

        case 'q': return 0x4;
        case 'w': return 0x5;
        case 'e': return 0x6;
        case 'r': return 0xd;

        case 'a': return 0x7;
        case 's': return 0x8;
        case 'd': return 0x9;
        case 'f': return 0xe;

        case 'z': return 0xa;
        case 'x': return 0x0;
        case 'c': return 0xb;
        case 'v': return 0xf;

        default:  return -1;
        }
    }

    class ThreadManager {
        std::thread t;
    public:
        template<typename... Args>
        ThreadManager(Args&&... args) {
            t = std::thread(std::forward<Args>(args)...);
        }
        ~ThreadManager() {
            if (t.joinable())
                t.join();
        }
    };
private:
    CreateLoggerSinks(loggerSinks, "Chip8App");
    Logger logger{ "Chip8App", loggerSinks };
    Chip8 chip8;

    SDL_Texture* sdlTexture{ nullptr };

public:
    Chip8App() {

    }

    int run(int argc, char** argv) {
        SDLApp::init(argc, argv, SDL_INIT_VIDEO | SDL_INIT_EVENTS);
        auto sdlapp = SDLApp::instance();
        sdlapp->createWindowAndRenderer("Chip8 Emulator (SDL3)", Chip8::GFX_WIDTH * WINDOW_SCALE, Chip8::GFX_HEIGHT * WINDOW_SCALE, 0);
        int r = 0;
        ThreadManager chip8Thread([&] {
            std::string filePath = getOpenFilePath();
            if (filePath.empty())
            {
                logger.error("No file selected. Exiting.");
                r = -1;
                return;
            }
            r = this->runChip8(filePath);
            });
        if (r < 0) return r;
        sdlapp->setEventHandler(SDL_EVENT_KEY_DOWN, [&](const SDL_Event& e) -> SDLApp::EventHandlerResult {
            sdlKeyPressHandler(true, e);
            return { false };
            });
        sdlapp->setEventHandler(SDL_EVENT_KEY_UP, [&](const SDL_Event& e) -> SDLApp::EventHandlerResult {
            sdlKeyPressHandler(false, e);
            return { false };
            });
        sdlapp->runEventLoop();
        return r;
    }
private:
    int getKeyIndex(unsigned char key) const {
        return keyMap(key);
    }

    int runChip8(std::string filePath) {
        // 初始化 Chip8
        if (!chip8.init())
        {
            logger.error("Failed to initialize Chip8 emulator.");
            return -1; // Failed to initialize Chip8
        }
        chip8.loadApp(filePath); // Load a Chip8 application (e.g., PONG)
        //KeyPressListener keyListener(consoleListenForKeyPresses, &chip8, &logger); // Start a thread to listen for key presses
        std::chrono::steady_clock::time_point tp = std::chrono::steady_clock::now();
        while (true)
        {
            auto err = chip8.emulateCycle(); // Emulate one cycle of the Chip8 CPU
            if (err != Chip8::SUCCESS)
            {
                logger.error("Error during emulation cycle: {}", static_cast<std::underlying_type_t<decltype(err)>>(err));
                break; // Exit on error
            }
            if (chip8.shouldDraw())
                chip8.draw([&](auto gfx) {
                this->sdlGraphicsRenderer(gfx);
                    }); // Draw the graphics (this will call the provided renderer function)
            //system("cls"); // Clear the console (for debugging purposes)
            //chip8.logKeyStates();
            auto now = std::chrono::steady_clock::now();
            if (now - tp >= std::chrono::milliseconds(CLOCK_CYCLE_DURATION))
            {
                tp = now;
                bool beep = false;
                chip8.tick(beep); // Update timers and sound
                if (beep)
                {
                    std::thread([] { Beep(650, 300); }).detach(); // Beep at 750 Hz for 300 ms
                    //std::cout << "\a"; // Also print a beep character to the console
                    //logger.info("Beep!");
                }
            }
            std::this_thread::sleep_for(std::chrono::microseconds(1)); // Sleep for a short duration to prevent high CPU usage
        }
        return 0;
    }

    static std::string getOpenFilePath() {
        OPENFILENAMEA ofn; // 定义 OPENFILENAME 结构体
        CHAR szFile[MAX_PATH] = { 0 }; // 用于存储选中文件路径
        ZeroMemory(&ofn, sizeof(ofn)); // 初始化结构体为零
        ofn.lStructSize = sizeof(ofn); // 设置结构体大小
        ofn.hwndOwner = NULL; // 对话框的父窗口句柄，可为 NULL
        ofn.lpstrFilter = "Chip8 文件\0*.ch8\0所有文件\0*.*\0"; // 文件类型过滤器
        ofn.nFilterIndex = 1; // 默认选择第一个过滤器
        ofn.lpstrFile = szFile; // 存储返回的文件路径
        ofn.nMaxFile = MAX_PATH; // 缓冲区大小
        ofn.lpstrTitle = "请选择一个文件"; // 对话框标题
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST; // 必须选择存在的文件和路径
        GetOpenFileNameA(&ofn);
        return szFile; // 返回选中的文件路径
    }

    void consoleInit() {
        int width = 64;
        int height = 32;
        // 获取标准输入句柄
        auto hStdin = GetStdHandle(STD_INPUT_HANDLE);
        auto hStdOut = GetStdHandle(STD_OUTPUT_HANDLE);
        HWND hWndConsole = GetConsoleWindow();
        Sleep(300);
        // 获取当前控制台模式
        DWORD mode = 0;
        GetConsoleMode(hStdin, &mode);
        // 禁用输入回显和行缓冲，启用原始模式
        SetConsoleMode(hStdin, mode & ~(ENABLE_ECHO_INPUT | ENABLE_LINE_INPUT) | ENABLE_PROCESSED_INPUT);
        COORD bufferSize;
        bufferSize.X = width; // 宽度
        bufferSize.Y = height; // 高度（缓冲区可以比窗口大）
        if (!SetConsoleScreenBufferSize(hStdOut, bufferSize))
            logger.error("Setting buffer size failed");
        // 设置窗口大小（显示区域）
        //SMALL_RECT windowRect;
        //windowRect.Left = 0;
        //windowRect.Top = 0;
        //windowRect.Right = width; // 宽度
        //windowRect.Bottom = height; // 高度
        //if (!SetConsoleWindowInfo(hStdOut, TRUE, &windowRect))
        //    logger.error("Setting window size failed");
        SetWindowPos(hWndConsole, NULL, 0, 0, width * 8, height * 16, SWP_NOMOVE | SWP_NOZORDER);
        MoveWindow(hWndConsole, 0, 0, width * 8, height * 16, 1);
    }

    void consoleKeyPressListener(Chip8* chip8)
    {
        auto hStdin = GetStdHandle(STD_INPUT_HANDLE);
        DWORD mode = 0;
        GetConsoleMode(hStdin, &mode);
        SetConsoleMode(hStdin, mode | ENABLE_WINDOW_INPUT | ENABLE_MOUSE_INPUT);
        INPUT_RECORD inputRecord;
        DWORD eventsRead;
        while (true)
        {
            // 读取控制台输入事件
            if (!ReadConsoleInput(hStdin, &inputRecord, 1, &eventsRead))
            {
                logger.error("Error reading input.");
                break;
            }
            // 只处理键盘事件
            if (inputRecord.EventType == KEY_EVENT)
            {
                const KEY_EVENT_RECORD& keyEvent = inputRecord.Event.KeyEvent;
                // bKeyDown: TRUE = 按下, FALSE = 弹起
                const char* action = keyEvent.bKeyDown ? "pressed" : "released";
                logger.trace("Key: {}, virtual key code: {}, char: '{}', repeated count: {}", action, keyEvent.wVirtualKeyCode, keyEvent.uChar.AsciiChar, keyEvent.wRepeatCount);
                auto index = getKeyIndex(keyEvent.uChar.AsciiChar);
                if (index >= 0)
                    chip8->setKeyPress(index, keyEvent.bKeyDown);
            }
        }
        // 恢复原始模式
        SetConsoleMode(hStdin, mode);
    }

    void consoleGraphicsRenderer(const std::array<Chip8::Byte, Chip8::GFX_WIDTH* Chip8::GFX_HEIGHT>& gfx)
    {
        system("cls"); // Clear the console
        for (size_t y = 0; y < Chip8::GFX_HEIGHT; ++y)
        {
            for (size_t x = 0; x < Chip8::GFX_WIDTH; ++x)
            {
                std::cout << (gfx[y * Chip8::GFX_WIDTH + x] ? "█" : " ");
            }
            std::cout << "\n";
        }
    }

    void sdlKeyPressHandler(bool down, const SDL_Event& e) {
        if (e.key.repeat) return; // Ignore key repeat events
        //logger.info("Key press, down: {}, key.down: {}, repeat: {}", down, e.key.down, e.key.repeat);
        auto idx = getKeyIndex(e.key.key);
        if (idx < 0) return;
        chip8.setKeyPress(idx, e.key.down);
    }

    void sdlGraphicsRenderer(const std::array<Chip8::Byte, Chip8::GFX_WIDTH* Chip8::GFX_HEIGHT>& gfx) {
        if (!sdlTexture)
            sdlTexture = SDL_CreateTexture(SDL_GetRenderer(SDL_GetWindowFromID(SDLApp::instance()->getMainWindowId())), SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_STREAMING, Chip8::GFX_WIDTH * WINDOW_SCALE, Chip8::GFX_HEIGHT * WINDOW_SCALE);
        if (!sdlTexture)
        {
            logger.error("Failed to create SDL texture: {}", SDL_GetError());
            return;
        }
        std::vector<Uint32> pixels(Chip8::GFX_WIDTH * WINDOW_SCALE * Chip8::GFX_HEIGHT * WINDOW_SCALE, 0);
        for (size_t y = 0; y < Chip8::GFX_HEIGHT; ++y)
        {
            for (size_t x = 0; x < Chip8::GFX_WIDTH; ++x)
            {
                Uint32 color = gfx[y * Chip8::GFX_WIDTH + x] ? 0xFFFFFFFF : 0xFF000000; // White for on, black for off
                for (size_t j = 0; j < WINDOW_SCALE; ++j)
                {
                    for (size_t i = 0; i < WINDOW_SCALE; ++i)
                    {
                        size_t idx = ((y * WINDOW_SCALE + j) * Chip8::GFX_WIDTH * WINDOW_SCALE) + (x * WINDOW_SCALE + i);
                        pixels[idx] = color;
                    }
                }
            }
        }

        SDL_UpdateTexture(sdlTexture, nullptr, pixels.data(), Chip8::GFX_WIDTH * WINDOW_SCALE * sizeof(Uint32));
        SDL_RenderClear(SDL_GetRenderer(SDL_GetWindowFromID(SDLApp::instance()->getMainWindowId())));
        SDL_RenderTexture(SDL_GetRenderer(SDL_GetWindowFromID(SDLApp::instance()->getMainWindowId())), sdlTexture, nullptr, nullptr);
        SDL_RenderPresent(SDL_GetRenderer(SDL_GetWindowFromID(SDLApp::instance()->getMainWindowId())));
    }
};

int main(int argc, char** argv)
{
    SetConsoleOutputCP(CP_UTF8);
    CreateLoggerSinks(loggerSinks, "main");
    Logger logger{ "main", loggerSinks };
    logger.setGlobalLevel(LogLevel::debug); // Set global log level to Trace for detailed logging
    logger.info("Hello, Chip8 Emulator!你好，Chip8模拟器！");
    Chip8App app;
    return app.run(argc, argv);
}