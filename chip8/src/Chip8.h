#pragma once
#include <array>
#include <bitset>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <stack>

constexpr size_t CHIP8_WIDTH = 64;
constexpr size_t CHIP8_HEIGHT = 32;

struct Chip8 {
public:
  Chip8();
  bool LoadRom(const std::filesystem::path& rom);
  void Cycle();
  void DecrementTimers();

  const std::bitset<CHIP8_HEIGHT * CHIP8_WIDTH>& GetDisplay() const {
    return display;
  }

  constexpr bool SoundPlaying() const { return 0 < sound_timer; }
  // Give key in hexadecimal value, eg 0xA for key A
  void KeyDown(uint8_t key);
  void KeyUp(uint8_t key);

private:
  std::array<uint8_t, 4096> memory;
  std::array<uint8_t, 16> V;
  std::stack<uint16_t> stack;

  uint16_t pc;
  uint16_t I;
  uint8_t delay_timer;
  uint8_t sound_timer;

  std::bitset<16> pressed_keys;
  std::optional<uint8_t> key_waiting_register;

  std::bitset<CHIP8_HEIGHT * CHIP8_WIDTH> display;

  void ExecuteOpcode(uint16_t op_code);
  void LoadFont();
};
