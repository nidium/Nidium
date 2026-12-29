/*
    Random trees that change : after each change the layout should be the one of the same tree laid out from nothing
    (patch/yoga_rounding.patch : 99.7% of them, 55% without). Prints a line for each that differs, "seed step nodes largest",
    then "CHANGES <same>/<layouts>".

    c++ -std=c++20 -O2 -w -I build/deps/yoga $(find build/deps/yoga/yoga -name '*.cpp') tests/yoga/changes.cpp -o changes
    ./changes [trees] [first seed] [quiet]

    SCALE=0 : nothing is rounded, what differs then is in the caches of Yoga. AVOID=<bits> : not these kinds of styles (style()).
*/
#include <yoga/Yoga.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <random>
#include <vector>
using namespace std;
static mt19937 rnd;
static int in(int n) { return rnd() % n; }
static bool one(int n) { return in(n) == 0; }
static float len() { static const float parts[] = { 0, 0.5, 0.25, 0.3, 0.33, 0.7 }; return in(90) + parts[in(6)]; }
static YGConfigRef config;
static int avoid = 0;

static YGSize Text(YGNodeConstRef node, float w, YGMeasureMode wm, float h, YGMeasureMode hm)
{
    const float all = 20.3f + (reinterpret_cast<uintptr_t>(YGNodeGetContext(node)) % 97) * 1.37f;
    const float width = wm == YGMeasureModeUndefined ? all : wm == YGMeasureModeExactly ? w : min(w, all);
    const float height = ceilf(all / max(width, 8.f)) * 13.7f;
    return { width, hm == YGMeasureModeExactly ? h : hm == YGMeasureModeAtMost ? min(h, height) : height };
}

static void style(YGNodeRef n)
{
    const int what = in(15);

    /* (a bit for each kind of style) */
    if (avoid >> what & 1) return;
    switch (what) {
        case 0: YGNodeStyleSetWidth(n, len() * 3); break;
        case 1: YGNodeStyleSetHeight(n, len() * 2); break;
        case 2: if (one(2)) YGNodeStyleSetWidthPercent(n, 10 + in(90)); else YGNodeStyleSetWidthCalc(n, len() - 30, 10 + in(90)); break;
        case 3: YGNodeStyleSetFlexGrow(n, in(3)); break;
        case 4: YGNodeStyleSetFlexDirection(n, YGFlexDirection(in(4))); break;
        case 5: YGNodeStyleSetAlignItems(n, one(3) ? YGAlignBaseline : YGAlign(1 + in(4))); break;
        case 6: YGNodeStyleSetJustifyContent(n, YGJustify(1 + in(5))); break;
        case 7: YGNodeStyleSetFlexWrap(n, YGWrap(in(3))); break;
        case 8: YGNodeStyleSetMargin(n, YGEdge(in(4)), len() / 5); break;
        case 9: YGNodeStyleSetPadding(n, YGEdge(in(4)), len() / 5); break;
        case 10: YGNodeStyleSetPositionType(n, YGPositionType(in(3))); break;
        case 11: YGNodeStyleSetPosition(n, YGEdge(in(4)), len() - 20); break;
        case 12: YGNodeStyleSetDisplay(n, one(4) ? YGDisplayNone : one(3) ? YGDisplayContents : one(4) ? YGDisplayGrid : YGDisplayFlex); break;
        case 13: YGNodeStyleSetFlexBasis(n, len()); break;
        case 14: YGNodeStyleSetMaxWidth(n, 30 + len()); break;
    }
}

static YGNodeRef make(int depth)
{
    YGNodeRef n = YGNodeNewWithConfig(config);

    for (int i = in(5); i > 0; i--) style(n);
    if (one(8)) YGNodeSetAlwaysFormsContainingBlock(n, true);
    if (depth > 0 && !one(5)) {
        for (int i = in(4); i >= 0; i--) YGNodeInsertChild(n, make(depth - 1), YGNodeGetChildCount(n));
    } else {
        YGNodeSetContext(n, reinterpret_cast<void *>(uintptr_t(1 + in(1000))));
        YGNodeSetMeasureFunc(n, Text);
        if (one(2)) YGNodeSetNodeType(n, YGNodeTypeText);
    }
    return n;
}

static YGNodeRef copy(YGNodeRef from)
{
    YGNodeRef n = YGNodeNewWithConfig(config);

    YGNodeCopyStyle(n, from);
    YGNodeSetAlwaysFormsContainingBlock(n, YGNodeGetAlwaysFormsContainingBlock(from));
    YGNodeSetContext(n, YGNodeGetContext(from));
    if (YGNodeHasMeasureFunc(from)) YGNodeSetMeasureFunc(n, Text);
    YGNodeSetNodeType(n, YGNodeGetNodeType(from));
    for (size_t i = 0; i < YGNodeGetChildCount(from); i++) YGNodeInsertChild(n, copy(YGNodeGetChild(from, i)), i);
    return n;
}

static void list(YGNodeRef n, vector<YGNodeRef> &all)
{
    all.push_back(n);
    for (size_t i = 0; i < YGNodeGetChildCount(n); i++) list(YGNodeGetChild(n, i), all);
}

static void compare(YGNodeRef a, YGNodeRef b, int *count, float *most)
{
    if (YGNodeStyleGetDisplay(a) == YGDisplayNone) return;
    const float d[] = { YGNodeLayoutGetLeft(a) - YGNodeLayoutGetLeft(b), YGNodeLayoutGetTop(a) - YGNodeLayoutGetTop(b),
                        YGNodeLayoutGetWidth(a) - YGNodeLayoutGetWidth(b), YGNodeLayoutGetHeight(a) - YGNodeLayoutGetHeight(b) };
    float worst = 0;
    for (float v : d) worst = max(worst, isnan(v) ? 0 : fabsf(v));
    /* (display: contents has no box, where it is means nothing) */
    if (worst > 0.001f && YGNodeStyleGetDisplay(a) != YGDisplayContents) { (*count)++; *most = max(*most, worst); }
    for (size_t i = 0; i < YGNodeGetChildCount(a); i++) compare(YGNodeGetChild(a, i), YGNodeGetChild(b, i), count, most);
}

int main(int argc, char **argv)
{
    const int trees = argc > 1 ? atoi(argv[1]) : 2000, first = argc > 2 ? atoi(argv[2]) : 1;
    int same = 0, layouts = 0;

    for (int seed = first; seed < first + trees; seed++) {
        rnd.seed(seed);
        config = YGConfigNew();
        YGConfigSetErrata(config, YGErrataNone);
        YGConfigSetExperimentalFeatureEnabled(config, YGExperimentalFeatureWebFlexBasis, true);
        const float scales[] = { 1, 2, 1.5, 3 };
        const float scale = scales[in(4)];
        YGConfigSetPointScaleFactor(config, getenv("SCALE") ? atof(getenv("SCALE")) : scale);
        avoid = getenv("AVOID") ? atoi(getenv("AVOID")) : 0;

        YGNodeRef root = make(5);
        float width = 400.5f;

        for (int step = 0; step < 14; step++) {
            for (int i = step ? 1 + in(2) : 0; i > 0; i--) {
                vector<YGNodeRef> all;
                list(root, all);
                YGNodeRef n = all[in(all.size())], parent = YGNodeGetParent(n);
                switch (in(8)) {
                    case 0: if (parent) { YGNodeRemoveChild(parent, n); YGNodeFreeRecursive(n); } break;
                    case 1: if (!YGNodeHasMeasureFunc(n)) YGNodeInsertChild(n, make(2), in(YGNodeGetChildCount(n) + 1)); break;
                    case 2: if (parent) { /* somewhere else, with the layout it has */
                                YGNodeRemoveChild(parent, n);
                                vector<YGNodeRef> others; list(root, others);
                                YGNodeRef to = others[in(others.size())];
                                if (YGNodeHasMeasureFunc(to)) to = parent;
                                YGNodeInsertChild(to, n, in(YGNodeGetChildCount(to) + 1)); } break;
                    case 3: if (YGNodeHasMeasureFunc(n)) { YGNodeSetContext(n, reinterpret_cast<void *>(uintptr_t(1 + in(1000)))); YGNodeMarkDirty(n); } break;
                    case 4: if (one(4)) width = 300 + len(); break;
                    default: style(n);
                }
            }

            YGNodeRef other = copy(root);
            YGNodeCalculateLayout(root, width, 700, YGDirectionLTR);
            YGNodeCalculateLayout(other, width, 700, YGDirectionLTR);
            int count = 0; float most = 0;
            compare(root, other, &count, &most);
            layouts++;
            if (count == 0) same++; else if (argc <= 3) printf("%d %d %d %.3f\n", seed, step, count, most);
            YGNodeFreeRecursive(other);
        }
        YGNodeFreeRecursive(root);
        YGConfigFree(config);
    }
    printf("CHANGES %d/%d\n", same, layouts);
}
