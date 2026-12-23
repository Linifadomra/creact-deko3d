#include <doctest/doctest.h>

#include "render/backend/draw/draw_instances.h"
#include "render/backend/draw/draw_types.h"
#include "render/backend/draw/shadow_blur.h"
#include "render/backend/shadow_geometry.h"

#if defined(CREACT_NX_HAS_GL_ADAPTER)
#include "render/backend/gl/glsl_adapter.h"
#endif

#include <algorithm>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>

namespace {
    std::string readText(const std::string &path) {
        std::ifstream in(path, std::ios::binary);
        REQUIRE_MESSAGE(in.good(), "cannot read " << path);
        std::stringstream buffer;
        buffer << in.rdbuf();
        std::string text = buffer.str();
        text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());

        return text;
    }

    std::string nxShader(const std::string &name) {
        return readText(std::string(CREACT_NX_SHADER_SOURCE_DIR) + "/" + name);
    }

    std::string creactShader(const std::string &name) {
        return readText(std::string(CREACT_SHADER_SOURCE_DIR) + "/" + name);
    }

    size_t occurrences(std::string_view text, std::string_view needle) {
        size_t count = 0;
        for (size_t at = text.find(needle); at != std::string_view::npos; at = text.find(needle, at + needle.size())) {
            ++count;
        }

        return count;
    }

    std::string shaderNumber(float value) {
        std::string text = std::to_string(value);
        text.erase(text.find_last_not_of('0') + 1);
        if (text.ends_with('.')) text += '0';

        return text;
    }

    template<typename Instance>
    void checkInstanceInputs(const std::string &stem) {
        INFO(stem);
        CHECK(occurrences(nxShader(stem + ".vert.glsl"), " in vec4 inst") ==
              creact::instanceAttributeCount<Instance>());
    }
}

TEST_CASE("deko3d shaders read every instance attribute creact writes") {
    checkInstanceInputs<creact::BoxInstance>("box");
    checkInstanceInputs<creact::TextInstance>("text");
    checkInstanceInputs<creact::ImageInstance>("image");
}

TEST_CASE("the deko3d box shader takes one color per gradient stop") {
    CHECK(occurrences(nxShader("box.vert.glsl"), "instGradColor") == 2 * creact::kInstanceGradientStops);
}

TEST_CASE("the deko3d blur kernel has as many taps as creact's blur schedule reaches") {
    CHECK(occurrences(nxShader("blur.frag.glsl"), "const float kW") == size_t(creact::kBlurKernelHalfTaps) + 1);
}

TEST_CASE("deko3d shaders switch to soft shadows at the same blur as creact's draw list") {
    CHECK(occurrences(nxShader("box.frag.glsl"), "blur > " + shaderNumber(creact::kSharpShadowBlur)) == 1);
    CHECK(occurrences(nxShader("text.frag.glsl"), "blur <= " + shaderNumber(creact::kSharpShadowBlur)) == 1);
}

#if defined(CREACT_NX_HAS_GL_ADAPTER)

TEST_CASE("deko3d shaders match creact's canonical ones apart from binding qualifiers") {
    using creact::glsl::adaptForGl;
    using creact::glsl::Stage;
    constexpr const char *kPrefix = "#version 330 core\n";

    for (const char *stem: {"box", "text", "image", "effect", "blit"}) {
        for (const char *stage: {".vert", ".frag"}) {
            const std::string name = std::string(stem) + stage + ".glsl";
            const Stage kind = std::string_view(stage) == ".vert" ? Stage::Vertex : Stage::Fragment;
            INFO(name);
            CHECK(adaptForGl(nxShader(name), kind, kPrefix) == adaptForGl(creactShader(name), kind, kPrefix));
        }
    }
}

#endif
