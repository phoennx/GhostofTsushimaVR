#include "../mod/src/lens_fit.h"
#include "../mod/src/afw_grid.h"
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace lens_fit;
constexpr float rad = 0.01745329252f;
int main() {
    // Quest 3: 54/40/44/55 degrees, mirrored.
    const float quest[2][4] = {{-54*rad, 40*rad, 44*rad, -55*rad}, {-40*rad, 54*rad, 44*rad, -55*rad}};
    const Shape both = shape(quest, true, 3*rad), own = shape(quest, false, 3*rad);
    const Size fitted = size(both, 2432);
    assert(fitted.width == 2176 && fitted.height == 1888);
    // Horizontal density is the square's, and the vertical one matches it.
    const float before = 2432 / (2*std::tan(57*rad));
    assert(std::fabs(fitted.width / (2*std::tan(54*rad)) / before - 1) < .003f);
    assert(std::fabs(fitted.height / (std::tan(44*rad) + std::tan(55*rad)) / before - 1) < .003f);
    assert(valid(own) && own.h > both.h);
    // No margin to cut: the width stays, only the unused height goes.
    assert(size(shape(quest, true, 0), 2432).width == 2432);
    // A lens taller than wide never gets more pixels than the square.
    const float tall[2][4] = {{-40*rad, 40*rad, 50*rad, -50*rad}, {-40*rad, 40*rad, 50*rad, -50*rad}};
    assert(shape(tall, true, 3*rad).h == 1);
    // Angles not published yet, or unusable: unknown.
    const float none[2][4] = {};
    float bad[2][4] = {{-54*rad, 40*rad, 44*rad, -55*rad}, {-40*rad, NAN, 44*rad, -55*rad}};
    assert(!valid(shape(none, true, 3*rad)) && !valid(shape(bad, false, 3*rad)));
    bad[1][1] = 82*rad;
    assert(!valid(shape(bad, true, 3*rad)));
    // Saved text survives a round trip; anything else keeps the square.
    wchar_t text[32];
    std::swprintf(text, 32, L"%.4fx%.4f", both.w, both.h);
    const Size again = size(parse(text), 2432);
    assert(again.width == fitted.width && again.height == fitted.height);
    for (const wchar_t *t : {L"", L"square", L"0.9", L"0.9x0.8z", L"0x0", L"1.2x0.8", L"nanxnan"}) assert(!size(parse(t), 2432).width);
    assert(!size(both, 0).width && !size(both, 560).width);
    // AFW's own source grid still accepts the image without a margin, at the fitted width.
    float grid[2][4];
    for (int e = 0; e < 2; e++) for (int k = 0; k < 4; k++) grid[e][k] = quest[e][k];
    assert(afw_grid::pack(quest, grid, unsigned(fitted.width)));
    for (int dst = 0; dst < 2; dst++) assert(afw_grid::match(grid[1-dst], grid[dst], dst, quest[0], quest[1]));
    puts("lens fit: PASS");
}
