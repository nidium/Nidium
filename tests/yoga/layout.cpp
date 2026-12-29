/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
/*
    Lays out the trees compare.py gives (one node a line : tree, parent, properties) with the Yoga it's linked with,
    and writes the rectangle of each node : left top width height, from its parent.

    usage: layout <errata> <web flex basis: 0 or 1> < trees
*/
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include <yoga/Yoga.h>

struct Length
{
    enum { kNone, kPoints, kPercent, kCalc, kAuto } kind;
    float value;
    float percent = 0;
};

static Length ToLength(const std::string &text)
{
    if (text == "auto") {
        return { Length::kAuto, 0 };
    }

    float percent, points;

    if (sscanf(text.c_str(), "calc(%f%%_+_%fpx)", &percent, &points) == 2) {
        return { Length::kCalc, points, percent };
    }

    return { text.back() == '%' ? Length::kPercent : Length::kPoints, strtof(text.c_str(), nullptr) };
}

/* A Yoga without patch/yoga_calc.patch has no calc() */
#if __has_include(<yoga/style/StyleLengthUnit.h>)
#define CALC(name, ...) YGNodeStyleSet##name##Calc(node __VA_OPT__(, ) __VA_ARGS__, length.value, length.percent)
#else
#define CALC(name, ...) (fprintf(stderr, "this Yoga has no calc()\n"), exit(1))
#endif

#define LENGTH(name, ...)                                                                                              \
    (length.kind == Length::kCalc ? CALC(name __VA_OPT__(, ) __VA_ARGS__) : length.kind == Length::kPercent ? YGNodeStyleSet##name##Percent(node __VA_OPT__(, ) __VA_ARGS__, length.value)  \
                                     : YGNodeStyleSet##name(node __VA_OPT__(, ) __VA_ARGS__, length.value))

template <typename E>
static E Keyword(const std::string &value, const char *(*name)(E), int count)
{
    for (int i = 0; i < count; i++) {
        if (value == name(static_cast<E>(i))) {
            return static_cast<E>(i);
        }
    }

    fprintf(stderr, "%s isn't known\n", value.c_str());
    exit(1);
}

static void Set(YGNodeRef node, const std::string &name, const std::string &value)
{
    const Length length = ToLength(value);

    if (name == "flex-direction") YGNodeStyleSetFlexDirection(node, Keyword(value, YGFlexDirectionToString, 4));
    else if (name == "flex-wrap") YGNodeStyleSetFlexWrap(node, value == "nowrap" ? YGWrapNoWrap : YGWrapWrap);
    else if (name == "justify-content") YGNodeStyleSetJustifyContent(node, Keyword(value, YGJustifyToString, 6));
    else if (name == "align-items") YGNodeStyleSetAlignItems(node, Keyword(value, YGAlignToString, 8));
    else if (name == "align-self") YGNodeStyleSetAlignSelf(node, Keyword(value, YGAlignToString, 8));
    else if (name == "flex-grow") YGNodeStyleSetFlexGrow(node, length.value);
    else if (name == "flex-shrink") YGNodeStyleSetFlexShrink(node, length.value);
    else if (name == "flex-basis") length.kind == Length::kAuto ? YGNodeStyleSetFlexBasisAuto(node) : LENGTH(FlexBasis);
    else if (name == "width") LENGTH(Width);
    else if (name == "height") LENGTH(Height);
    else if (name == "min-width") LENGTH(MinWidth);
    else if (name == "min-height") LENGTH(MinHeight);
    else if (name == "max-width") LENGTH(MaxWidth);
    else if (name == "max-height") LENGTH(MaxHeight);
    else if (name == "aspect-ratio") YGNodeStyleSetAspectRatio(node, length.value);
    else if (name == "margin") LENGTH(Margin, YGEdgeAll);
    else if (name == "padding") LENGTH(Padding, YGEdgeAll);
    else if (name == "gap") LENGTH(Gap, YGGutterAll);
    else {
        fprintf(stderr, "%s isn't known\n", name.c_str());
        exit(1);
    }
}

int main(int argc, char **argv)
{
    YGConfigRef config = YGConfigNew();
    std::vector<YGNodeRef> nodes;
    std::string line, tree;

    YGConfigSetPointScaleFactor(config, 0);
    YGConfigSetErrata(config, static_cast<YGErrata>(atoi(argv[1])));
    YGConfigSetExperimentalFeatureEnabled(config, YGExperimentalFeatureWebFlexBasis, atoi(argv[2]) != 0);

    auto finish = [&] {
        if (nodes.empty()) {
            return;
        }

        YGNodeCalculateLayout(nodes[0], YGUndefined, YGUndefined, YGDirectionLTR);

        for (YGNodeRef node : nodes) {
            printf("%s %.3f %.3f %.3f %.3f\n", tree.c_str(), YGNodeLayoutGetLeft(node), YGNodeLayoutGetTop(node),
                   YGNodeLayoutGetWidth(node), YGNodeLayoutGetHeight(node));
        }

        YGNodeFreeRecursive(nodes[0]);
        nodes.clear();
    };

    while (std::getline(std::cin, line)) {
        std::istringstream words(line);
        std::string number, property;
        int parent;

        words >> number >> parent;

        if (number != tree) {
            finish();
            tree = number;
        }

        YGNodeRef node = YGNodeNewWithConfig(config);

        /* What isn't the same without a value */
        YGNodeStyleSetAlignContent(node, YGAlignStretch);
        YGNodeStyleSetFlexShrink(node, 1);

        while (words >> property) {
            const size_t colon = property.find(':');

            Set(node, property.substr(0, colon), property.substr(colon + 1));
        }

        if (parent >= 0) {
            YGNodeInsertChild(nodes[parent], node, YGNodeGetChildCount(nodes[parent]));
        }

        nodes.push_back(node);
    }

    finish();
    YGConfigFree(config);

    return 0;
}
