// src/main.cpp  

#include <Arduino.h>
#include "app/app.h"

static App app;

void setup() {
  app.Begin();
}

void loop() {
  app.Loop();
}
