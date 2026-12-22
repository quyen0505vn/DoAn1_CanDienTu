#pragma once
#include <Arduino.h>

enum KeyEvent {
  KEY_NONE = 0,
  KEY_DIGIT,     // vua them 1 so vao ma
  KEY_DELETE,    // vua xoa 1 so
  KEY_ENTER      // nhan Enter khi da du 3 so
};

void        keypadBegin();
KeyEvent    keypadPoll();        // goi moi vong loop, tra ve su kien (neu co)
void        keypadDiscard();     // doc va bo qua phim vua nhan (dung khi dang hien thong bao xac nhan)
const char* keypadCode();        // chuoi ma hien tai (0..3 so)
uint8_t     keypadLen();
void        keypadClear();