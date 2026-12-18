// Küçük yazılımsal 3D zar render motoru (flat shading + kenar yumuşatma).
// D6 = küp, D20 = ikosahedron. Çizim bir lv_canvas tamponuna yapılır.
#pragma once
#include <lvgl.h>

namespace dice3d {

struct Vec3 {
  float x, y, z;
};
struct Mat3 {
  float m[9];
};

enum Kind { D6 = 0, D20 = 1 };

struct Pose {
  Mat3 rot;      // model dönüşü
  float cx, cy;  // masadaki konum (piksel, canvas koordinatı)
  float size;    // ölçek (piksel)
  float lift;    // 0 = masada, 1 = havada
};

bool begin(int w, int h);  // tamponu ayırır (PSRAM varsa orada)
lv_color_t* buffer();

void clear();
void drawShadow(const Pose& p);
void drawDie(Kind k, const Pose& p);

Mat3 identity();
Mat3 mul(const Mat3& a, const Mat3& b);
Mat3 axisAngle(Vec3 axis, float angle);
// İstenen sayı üstte (kameraya dönük) ve okunur yönde olacak dönüş
Mat3 restingRotation(Kind k, int value, float jitterRad);

}  // namespace dice3d
