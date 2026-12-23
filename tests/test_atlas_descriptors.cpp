#include <doctest/doctest.h>

#include "atlas_descriptor_versions.h"

using creact::AtlasDescriptorVersions;
using creact::AtlasPageKind;

TEST_CASE("deko3d atlas descriptors: nothing is written before the atlas image exists") {
    AtlasDescriptorVersions descriptors;
    CHECK_FALSE(descriptors.needsWrite(AtlasPageKind::Alpha, 0));
    CHECK_FALSE(descriptors.needsWrite(AtlasPageKind::Color, 0));
}

TEST_CASE("deko3d atlas descriptors: an image is written once") {
    AtlasDescriptorVersions descriptors;
    REQUIRE(descriptors.needsWrite(AtlasPageKind::Alpha, 1));

    descriptors.markWritten(AtlasPageKind::Alpha, 1);
    CHECK_FALSE(descriptors.needsWrite(AtlasPageKind::Alpha, 1));
}

TEST_CASE("deko3d atlas descriptors: a grown atlas image is written again") {
    AtlasDescriptorVersions descriptors;
    descriptors.markWritten(AtlasPageKind::Alpha, 1);

    CHECK(descriptors.needsWrite(AtlasPageKind::Alpha, 2));
}

TEST_CASE("deko3d atlas descriptors: each page keeps its own written image") {
    AtlasDescriptorVersions descriptors;
    descriptors.markWritten(AtlasPageKind::Alpha, 1);

    CHECK(descriptors.needsWrite(AtlasPageKind::Color, 1));
    CHECK_FALSE(descriptors.needsWrite(AtlasPageKind::Alpha, 1));
}

TEST_CASE("deko3d atlas descriptors: a reset device writes every image again") {
    AtlasDescriptorVersions descriptors;
    descriptors.markWritten(AtlasPageKind::Alpha, 3);
    descriptors.markWritten(AtlasPageKind::Color, 4);

    descriptors.reset();
    CHECK(descriptors.needsWrite(AtlasPageKind::Alpha, 3));
    CHECK(descriptors.needsWrite(AtlasPageKind::Color, 4));
}
