#include "keypad_input.h"
#include <Keypad.h>
#include "config.h"

// Bo cuc phim (tren xuong, trai sang phai): 1 2 3 / 4 5 6 / 7 8 9 / Xoa 0 Enter
// 'C' = Xoa, 'E' = Enter
static const byte ROWS = 4;
static const byte COLS = 3;
static char keys[ROWS][COLS] = {
  {'1', '2', '3'},
  {'4', '5', '6'},
  {'7', '8', '9'},
  {'C', '0', 'E'}
};
static byte rowPins[ROWS] = KEYPAD_ROW_PINS;
static byte colPins[COLS] = KEYPAD_COL_PINS;

static Keypad s_keypad = Keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS);

static char    s_code[PRODUCT_CODE_LEN + 1] = "";
static uint8_t s_len = 0;

void keypadBegin() {
  s_keypad.setDebounceTime(20);
  keypadClear();
}

KeyEvent keypadPoll() {
  char k = s_keypad.getKey();
  if (!k) return KEY_NONE;

  if (k >= '0' && k <= '9') {
    if (s_len < PRODUCT_CODE_LEN) {
      s_code[s_len++] = k;
      s_code[s_len] = 0;
      return KEY_DIGIT;
    }
    return KEY_NONE;                 // da du 3 so, bo qua
  }
  if (k == 'C') {
    if (s_len > 0) {
      s_code[--s_len] = 0;
      return KEY_DELETE;
    }
    return KEY_NONE;
  }
  if (k == 'E') {
    return (s_len == PRODUCT_CODE_LEN) ? KEY_ENTER : KEY_NONE;   // chi cho Enter khi du 3 so
  }
  return KEY_NONE;
}

void keypadDiscard() { s_keypad.getKey(); }

const char* keypadCode() { return s_code; }
uint8_t     keypadLen()  { return s_len; }

void keypadClear() {
  s_len = 0;
  s_code[0] = 0;
}