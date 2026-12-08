// Holiday finish-line animation, full screen (64x32).
//
// A string of twinkling holiday lights hangs across the top the whole time.
// Loop:
//   1. RUN  - snow falls, a runner in a Santa hat sprints toward a checkered
//             finish post, breaks the tape, confetti bursts, runner exits right.
//   2. GIFT - a black "JD" gift box with a red ribbon drops in and bounces,
//             then "HAPPY HOLIDAYS" scrolls in from the right and slides
//             behind the box. Then the loop starts over.

#include "matrix_display.h"

namespace {

// ---- Colors --------------------------------------------------------------
inline uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) { return matrix.color565(r, g, b); }

// ---- Layout ----------------------------------------------------------------
const int ZONE_TOP    = 0;                  // full screen
const int GROUND_Y    = HEIGHT - 1;         // 31: snowy ground
const int POST_X      = 52;                 // finish post (2 px wide)
const int TAPE_Y      = 24;
const int TAPE_START  = 47;                 // tape runs from here to the post
const int BOX_X       = 1;
const int BOX_W       = 19;
const int BOX_H       = 11;
const int BOX_REST_Y  = GROUND_Y - BOX_H;   // 20
const int TEXT_Y      = 22;
const char* GREETING  = "HAPPY HOLIDAYS";

// ---- Timing (ms) -----------------------------------------------------------
const uint32_t RUN_STEP_MS     = 45;   // runner moves 1 px per step
const uint32_t PHYSICS_STEP_MS = 30;   // snow + confetti
const uint32_t DROP_MS         = 500;
const uint32_t BOUNCE_MS       = 220;
const uint32_t TEXT_DELAY_MS   = 900;
const uint32_t TEXT_STEP_MS    = 40;
const uint32_t END_HOLD_MS     = 800;

// ---- State -----------------------------------------------------------------
enum Phase { PHASE_RUN, PHASE_GIFT };

struct Flake { float x, y, speed; };
struct Confetti { float x, y, vx, vy; uint16_t color; bool alive; };

const int NUM_FLAKES   = 14;
const int NUM_CONFETTI = 26;

Flake    flakes[NUM_FLAKES];
Confetti confetti[NUM_CONFETTI];
bool     flakesReady = false;

Phase    phase = PHASE_RUN;
uint32_t phaseStart = 0;
uint32_t lastRunStep = 0;
uint32_t lastPhysicsStep = 0;
int      runnerX = -6;
bool     tapeBroken = false;

// ---- Clipped drawing (never touch the widget zone above) --------------------
void px(int x, int y, uint16_t c) {
  if (x >= 0 && x < WIDTH && y >= ZONE_TOP && y < HEIGHT) matrix.drawPixel(x, y, c);
}

void rect(int x, int y, int w, int h, uint16_t c) {
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) px(x + i, y + j, c);
}

// ---- Snow --------------------------------------------------------------------
void resetFlake(Flake& f, bool anywhere) {
  f.x = random(0, WIDTH);
  f.y = anywhere ? random(ZONE_TOP, GROUND_Y) : ZONE_TOP;
  f.speed = 0.15f + random(0, 100) / 400.0f;   // 0.15 .. 0.40 px per step
}

void stepSnow() {
  for (int i = 0; i < NUM_FLAKES; i++) {
    Flake& f = flakes[i];
    f.y += f.speed;
    if (random(0, 12) == 0) f.x += random(-1, 2);  // gentle drift
    if (f.y >= GROUND_Y || f.x < 0 || f.x >= WIDTH) resetFlake(f, false);
  }
}

void drawSnow() {
  uint16_t c = rgb(150, 150, 170);
  for (int i = 0; i < NUM_FLAKES; i++) px((int)flakes[i].x, (int)flakes[i].y, c);
}

void drawGround() {
  for (int x = 0; x < WIDTH; x++) {
    // Slightly uneven snow: brighter every few pixels.
    px(x, GROUND_Y, (x % 5 == 0) ? rgb(220, 220, 240) : rgb(130, 130, 150));
  }
}

// ---- Holiday lights strung across the top -----------------------------------
void drawLights() {
  const int SPAN = 16;  // one droop of wire every 16 px
  uint16_t wire = rgb(30, 60, 30);
  const uint16_t bulbs[] = {
    rgb(255, 0, 0), rgb(0, 220, 0), rgb(255, 170, 0), rgb(0, 90, 255)
  };

  // Wire: a shallow curve that sags 3 px in the middle of each span
  for (int x = 0; x < WIDTH; x++) {
    int d = (x % SPAN) - SPAN / 2;                // -8 .. 7
    int sag = 3 - (d * d * 3) / ((SPAN / 2) * (SPAN / 2));
    px(x, 1 + sag, wire);
  }

  // Bulbs hang under the wire every 4 px and twinkle in a chase pattern
  int phase = (millis() / 400) % 4;
  for (int i = 0, x = 2; x < WIDTH; x += 4, i++) {
    int d = (x % SPAN) - SPAN / 2;
    int sag = 3 - (d * d * 3) / ((SPAN / 2) * (SPAN / 2));
    uint16_t c = bulbs[i % 4];
    bool dim = ((i + phase) % 4) == 0;
    if (dim) {
      c = ((c >> 2) & 0x39E7);                    // quarter brightness
    }
    px(x, 2 + sag, c);
    px(x, 3 + sag, c);
  }
}

// ---- Confetti ------------------------------------------------------------------
void spawnConfetti(int x, int y) {
  const uint16_t palette[] = {
    rgb(255, 0, 0), rgb(0, 200, 0), rgb(255, 190, 0), rgb(255, 255, 255)
  };
  for (int i = 0; i < NUM_CONFETTI; i++) {
    Confetti& p = confetti[i];
    p.x = x;
    p.y = y;
    p.vx = (random(-120, 121)) / 100.0f;      // -1.2 .. 1.2
    p.vy = -(random(30, 190)) / 100.0f;       // -0.3 .. -1.9 (up)
    p.color = palette[i % 4];
    p.alive = true;
  }
}

void stepConfetti() {
  for (int i = 0; i < NUM_CONFETTI; i++) {
    Confetti& p = confetti[i];
    if (!p.alive) continue;
    p.x += p.vx;
    p.y += p.vy;
    p.vy += 0.09f;          // gravity
    p.vx *= 0.97f;          // air drag
    if (p.y >= GROUND_Y || p.x < -2 || p.x > WIDTH + 2) p.alive = false;
  }
}

bool confettiActive() {
  for (int i = 0; i < NUM_CONFETTI; i++) if (confetti[i].alive) return true;
  return false;
}

void drawConfetti() {
  for (int i = 0; i < NUM_CONFETTI; i++)
    if (confetti[i].alive) px((int)confetti[i].x, (int)confetti[i].y, confetti[i].color);
}

// ---- Finish line ---------------------------------------------------------------
void drawFinishPost() {
  uint16_t white = rgb(230, 230, 230);
  uint16_t dark  = rgb(40, 40, 40);
  for (int y = 17; y < GROUND_Y; y++)
    for (int x = POST_X; x < POST_X + 2; x++)
      px(x, y, ((x + y) & 1) ? white : dark);

  uint16_t red = rgb(255, 0, 0);
  if (!tapeBroken) {
    for (int x = TAPE_START; x < POST_X; x++) px(x, TAPE_Y, red);
  } else {
    // Broken tape hangs off the post.
    px(POST_X - 1, TAPE_Y, red);
    px(POST_X - 1, TAPE_Y + 1, red);
    px(POST_X - 2, TAPE_Y + 2, red);
    px(POST_X - 2, TAPE_Y + 3, red);
  }
}

// ---- Runner (5 px wide, faces right, feet on y = 30) -----------------------------
void drawRunner(int rx, int frame, bool celebrating) {
  uint16_t hatRed = rgb(230, 0, 0);
  uint16_t white  = rgb(255, 255, 255);
  uint16_t skin   = rgb(230, 160, 110);
  uint16_t shirt  = rgb(0, 170, 40);
  uint16_t shorts = rgb(200, 0, 0);

  // Santa hat, flopping back while running
  px(rx + 0, 19, white);                     // pom-pom
  px(rx + 1, 20, hatRed); px(rx + 2, 20, hatRed);
  rect(rx + 1, 21, 3, 1, white);             // brim
  rect(rx + 1, 22, 3, 1, skin);              // face
  px(rx + 3, 22, rgb(40, 20, 10));           // eye looking ahead

  rect(rx + 1, 23, 3, 4, shirt);             // body
  rect(rx + 1, 27, 3, 1, shorts);

  if (celebrating) {                          // arms up
    px(rx + 0, 22, skin); px(rx + 0, 21, skin);
    px(rx + 4, 22, skin); px(rx + 4, 21, skin);
  } else if (frame == 0) {                    // arms swinging
    px(rx + 4, 24, skin); px(rx + 0, 25, skin);
  } else {
    px(rx + 0, 24, skin); px(rx + 4, 25, skin);
  }

  if (frame == 0) {                           // stride
    px(rx + 1, 28, skin); px(rx + 0, 29, skin); px(rx + 0, 30, white);
    px(rx + 3, 28, skin); px(rx + 4, 29, skin); px(rx + 4, 30, white);
  } else {                                    // legs passing
    px(rx + 2, 28, skin); px(rx + 2, 29, skin);
    px(rx + 1, 30, white); px(rx + 3, 30, white);
  }
}

// ---- Gift box ----------------------------------------------------------------------
void drawGiftBox(int y, bool sparkle) {
  uint16_t red  = rgb(220, 0, 0);
  uint16_t gold = rgb(255, 190, 0);

  // Solid black block so the scrolling text disappears behind it.
  rect(0, y - 3, BOX_X + BOX_W + 1, BOX_H + 3, 0);

  // Red ribbon border around the black JD block
  for (int i = 0; i < BOX_W; i++) { px(BOX_X + i, y, red); px(BOX_X + i, y + BOX_H - 1, red); }
  for (int j = 0; j < BOX_H; j++) { px(BOX_X, y + j, red); px(BOX_X + BOX_W - 1, y + j, red); }

  // Bow on top
  int cx = BOX_X + BOX_W / 2;
  px(cx, y - 1, gold);
  px(cx - 1, y - 1, red); px(cx + 1, y - 1, red);
  px(cx - 2, y - 2, red); px(cx + 2, y - 2, red);
  px(cx - 3, y - 2, red); px(cx + 3, y - 2, red);
  px(cx - 2, y - 3, red); px(cx + 2, y - 3, red);

  // "JD" in white, only once it's fully inside the animation zone
  if (y + 2 >= ZONE_TOP) {
    matrix.setTextSize(1);
    matrix.setTextWrap(false);
    matrix.setTextColor(rgb(255, 255, 255));
    matrix.setCursor(BOX_X + 4, y + 2);
    matrix.print("JD");
  }

  if (sparkle) {
    const int sx[] = { BOX_X + 1, BOX_X + BOX_W, BOX_X + BOX_W, cx + 5 };
    const int sy[] = { y - 2,         y + 2,         y + BOX_H - 3, y - 3 };
    int k = (millis() / 180) % 4;
    px(sx[k], sy[k], gold);
  }
}

void drawGreeting(int x) {
  const uint16_t palette[] = { rgb(255, 30, 30), rgb(0, 200, 60), rgb(255, 255, 255) };
  matrix.setTextSize(1);
  matrix.setTextWrap(false);
  int n = 0;
  for (const char* p = GREETING; *p; p++, x += 6) {
    if (*p == ' ') continue;
    if (x > -6 && x < WIDTH) {
      matrix.setTextColor(palette[n % 3]);
      matrix.setCursor(x, TEXT_Y);
      matrix.print(*p);
    }
    n++;
  }
}

void startPhase(Phase p) {
  phase = p;
  phaseStart = millis();
  if (p == PHASE_RUN) {
    runnerX = -6;
    tapeBroken = false;
    lastRunStep = millis();
    for (int i = 0; i < NUM_CONFETTI; i++) confetti[i].alive = false;
  }
}

}  // namespace

void resetHolidayAnimation() {
  if (!flakesReady) {
    for (int i = 0; i < NUM_FLAKES; i++) resetFlake(flakes[i], true);
    flakesReady = true;
  }
  startPhase(PHASE_RUN);
}

void animateHoliday() {
  if (!flakesReady) resetHolidayAnimation();
  uint32_t now = millis();

  if (now - lastPhysicsStep >= PHYSICS_STEP_MS) {
    stepSnow();
    stepConfetti();
    lastPhysicsStep = now;
  }

  drawSnow();
  drawGround();
  drawLights();

  if (phase == PHASE_RUN) {
    if (now - lastRunStep >= RUN_STEP_MS) {
      runnerX++;
      lastRunStep = now;
      if (!tapeBroken && runnerX + 4 >= TAPE_START) {
        tapeBroken = true;
        spawnConfetti(TAPE_START + 2, TAPE_Y);
      }
    }

    drawFinishPost();
    int frame = (runnerX / 3) & 1;
    drawRunner(runnerX, frame, tapeBroken);
    drawConfetti();

    if (runnerX > WIDTH && !confettiActive()) startPhase(PHASE_GIFT);
    return;
  }

  // PHASE_GIFT
  uint32_t t = now - phaseStart;

  int boxY;
  if (t < DROP_MS) {                               // fall with gravity
    float k = (float)t / DROP_MS;
    boxY = (ZONE_TOP - BOX_H) + (int)((BOX_REST_Y - (ZONE_TOP - BOX_H)) * k * k);
  } else if (t < DROP_MS + BOUNCE_MS) {            // one small bounce
    float k = (float)(t - DROP_MS) / BOUNCE_MS;
    boxY = BOX_REST_Y - (int)(3 * sinf(3.14159f * k));
  } else {
    boxY = BOX_REST_Y;
  }

  int textWidth = strlen(GREETING) * 6;
  int textEndX = BOX_X - textWidth;                // fully hidden behind the box
  if (t >= TEXT_DELAY_MS) {
    int textX = WIDTH - (int)((t - TEXT_DELAY_MS) / TEXT_STEP_MS);
    if (textX > textEndX) drawGreeting(textX);
    else if (t > TEXT_DELAY_MS + (uint32_t)(WIDTH - textEndX) * TEXT_STEP_MS + END_HOLD_MS)
      startPhase(PHASE_RUN);
  }

  drawGiftBox(boxY, t > DROP_MS + BOUNCE_MS);
}
