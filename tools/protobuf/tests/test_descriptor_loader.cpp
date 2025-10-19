// Copyright (c) Meta Platforms, Inc. and affiliates.
#include "tools/protobuf/DescriptorLoader.h"
#include <gtest/gtest.h>
#include <fstream>
#include <google/protobuf/descriptor.pb.h>
#include "tools/protobuf/tests/integration/sample_person.pb.h"

using namespace openzl::protobuf;

namespace {

// Helper to create a descriptor file from a proto message
std::string createDescriptorFile(const std::string& filename)
{
    google::protobuf::FileDescriptorSet file_desc_set;

    // Get the descriptor for sample_person.proto
    const auto* file_desc =
            sample::Person::descriptor()->file();
    file_desc->CopyTo(file_desc_set.add_file());

    // Write to file
    std::ofstream ofs(filename, std::ios::binary);
    file_desc_set.SerializeToOstream(&ofs);

    return filename;
}

} // namespace

TEST(DescriptorLoader, LoadDescriptorFile)
{
    // Create a descriptor file
    std::string desc_file = "/tmp/test_person.desc";
    createDescriptorFile(desc_file);

    // Load the descriptor
    DescriptorLoader loader;
    auto pool = loader.loadDescriptorFile(desc_file);

    ASSERT_NE(pool, nullptr);

    // Verify we can find the Person message type
    const auto* desc = pool->FindMessageTypeByName("sample.Person");
    ASSERT_NE(desc, nullptr);
    EXPECT_EQ(desc->name(), "Person");
    EXPECT_EQ(desc->field_count(), 5);
}

TEST(DescriptorLoader, LoadProtoFile)
{
    DescriptorLoader loader;

    // Add the proto path
    loader.addProtoPath("tools/protobuf/tests/integration");

    // Load the .proto file
    auto pool = loader.loadProtoFile("sample_person.proto");

    ASSERT_NE(pool, nullptr);

    // Verify we can find the Person message type
    const auto* desc = pool->FindMessageTypeByName("sample.Person");
    ASSERT_NE(desc, nullptr);
    EXPECT_EQ(desc->name(), "Person");

    // Verify fields
    EXPECT_EQ(desc->field_count(), 5);
    EXPECT_EQ(desc->field(0)->name(), "name");
    EXPECT_EQ(desc->field(1)->name(), "age");
    EXPECT_EQ(desc->field(2)->name(), "email");
}

TEST(DescriptorLoader, LoadProtoFileWithNestedMessage)
{
    DescriptorLoader loader;
    loader.addProtoPath("tools/protobuf/tests/integration");

    auto pool = loader.loadProtoFile("sample_person.proto");

    // Find nested Address message
    const auto* desc = pool->FindMessageTypeByName("sample.Person.Address");
    ASSERT_NE(desc, nullptr);
    EXPECT_EQ(desc->name(), "Address");
    EXPECT_EQ(desc->field_count(), 4);
}

TEST(DescriptorLoader, ErrorOnMissingFile)
{
    DescriptorLoader loader;

    EXPECT_THROW(
            loader.loadDescriptorFile("/nonexistent/file.desc"),
            std::runtime_error);

    EXPECT_THROW(
            loader.loadProtoFile("nonexistent.proto"),
            std::runtime_error);
}

TEST(DescriptorLoader, MultipleProtoPath)
{
    DescriptorLoader loader;

    // Add multiple search paths
    loader.addProtoPath("tools/protobuf/tests/integration");
    loader.addProtoPath("/usr/include");

    auto pool = loader.loadProtoFile("sample_person.proto");

    ASSERT_NE(pool, nullptr);
    const auto* desc = pool->FindMessageTypeByName("sample.Person");
    ASSERT_NE(desc, nullptr);
}
