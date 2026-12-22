#pragma once
#include <Arduino.h>

void  scaleBegin();                 // khoi tao HX711, tare luc khoi dong
void  scaleUpdate();                // goi lien tuc trong loop()
bool  scaleValid();                 // dang doc duoc HX711
long  scaleGrams();                 // khoi luong (gram, da lam tron)
bool  scaleStable();                // khoi luong dang on dinh
bool  scaleOverload();              // vuot tai toi da
bool  scaleTare();                  // dat lai diem 0 (mat ~1 giay)
bool  scaleCalibrate(float knownGrams, float& newFactor);  // tinh he so tu vat chuan (chua luu)
bool  scaleSetFactor(float f);      // dat va luu he so hieu chuan