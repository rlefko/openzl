// Copyright (c) Meta Platforms, Inc. and affiliates.
#include "tools/protobuf/DynamicMessageHelper.h"
#include <gtest/gtest.h>
#include <google/protobuf/util/message_differencer.h>
#include "tools/protobuf/DescriptorLoader.h"
#include "tools/protobuf/ProtoDeserializer.h"
#include "tools/protobuf/ProtoSerializer.h"
#include "tools/protobuf/tests/integration/sample_person.pb.h"

using namespace openzl::protobuf;
using namespace google::protobuf;

TEST(DynamicMessageHelper, CreateMessage)
{
    DescriptorLoader loader;
    loader.addProtoPath("tools/protobuf/tests/integration");
    auto pool = loader.loadProtoFile("sample_person.proto");

    DynamicMessageHelper helper(std::move(pool));

    // Create a new Person message
    auto* person = helper.newMessage("sample.Person");
    ASSERT_NE(person, nullptr);

    // Verify it's the right type
    EXPECT_EQ(person->GetDescriptor()->full_name(), "sample.Person");
}

TEST(DynamicMessageHelper, SetFieldsAndSerialize)
{
    DescriptorLoader loader;
    loader.addProtoPath("tools/protobuf/tests/integration");
    auto pool = loader.loadProtoFile("sample_person.proto");

    DynamicMessageHelper helper(std::move(pool));

    // Create and populate a message
    auto* person   = helper.newMessage("sample.Person");
    auto* refl     = person->GetReflection();
    const auto* desc = person->GetDescriptor();

    refl->SetString(person, desc->FindFieldByName("name"), "John Doe");
    refl->SetInt32(person, desc->FindFieldByName("age"), 30);
    refl->SetString(
            person, desc->FindFieldByName("email"), "john@example.com");

    // Serialize to binary protobuf
    std::string serialized = person->SerializeAsString();
    EXPECT_GT(serialized.size(), 0);

    // Create another message and parse
    auto* person2 = helper.newMessage("sample.Person");
    ASSERT_TRUE(person2->ParseFromString(serialized));

    // Verify they're equivalent
    EXPECT_TRUE(util::MessageDifferencer::Equals(*person, *person2));
}

TEST(DynamicMessageHelper, RoundTripWithSerializer)
{
    DescriptorLoader loader;
    loader.addProtoPath("tools/protobuf/tests/integration");
    auto pool = loader.loadProtoFile("sample_person.proto");

    DynamicMessageHelper helper(std::move(pool));

    // Create a static message
    sample::Person static_person;
    static_person.set_name("Alice");
    static_person.set_age(25);
    static_person.set_email("alice@example.com");

    // Serialize with ProtoSerializer
    ProtoSerializer serializer;
    std::string zl_compressed = serializer.serialize(static_person);

    // Deserialize into dynamic message
    auto* dynamic_person = helper.newMessage("sample.Person");
    ProtoDeserializer deserializer;
    deserializer.deserialize(zl_compressed, *dynamic_person);

    // Verify equivalence
    EXPECT_TRUE(
            util::MessageDifferencer::Equals(static_person, *dynamic_person));
}

TEST(DynamicMessageHelper, ParseMessage)
{
    DescriptorLoader loader;
    loader.addProtoPath("tools/protobuf/tests/integration");
    auto pool = loader.loadProtoFile("sample_person.proto");

    DynamicMessageHelper helper(std::move(pool));

    // Create a static message and serialize it
    sample::Person static_person;
    static_person.set_name("Bob");
    static_person.set_age(35);
    std::string binary_data = static_person.SerializeAsString();

    // Parse into dynamic message using helper
    auto* dynamic_person =
            helper.parseMessage("sample.Person", binary_data);

    // Verify equivalence
    EXPECT_TRUE(
            util::MessageDifferencer::Equals(static_person, *dynamic_person));
}

TEST(DynamicMessageHelper, GetDescriptor)
{
    DescriptorLoader loader;
    loader.addProtoPath("tools/protobuf/tests/integration");
    auto pool = loader.loadProtoFile("sample_person.proto");

    DynamicMessageHelper helper(std::move(pool));

    const auto* desc = helper.getDescriptor("sample.Person");
    ASSERT_NE(desc, nullptr);
    EXPECT_EQ(desc->full_name(), "sample.Person");
    EXPECT_EQ(desc->field_count(), 5);

    // Non-existent message
    const auto* missing = helper.getDescriptor("nonexistent.Message");
    EXPECT_EQ(missing, nullptr);
}

TEST(DynamicMessageHelper, NestedMessages)
{
    DescriptorLoader loader;
    loader.addProtoPath("tools/protobuf/tests/integration");
    auto pool = loader.loadProtoFile("sample_person.proto");

    DynamicMessageHelper helper(std::move(pool));

    // Create a Person with nested Address
    auto* person   = helper.newMessage("sample.Person");
    auto* refl     = person->GetReflection();
    const auto* desc = person->GetDescriptor();

    // Set simple fields
    refl->SetString(person, desc->FindFieldByName("name"), "Charlie");

    // Get mutable nested message
    const auto* address_field = desc->FindFieldByName("address");
    auto* address = refl->MutableMessage(person, address_field);

    const auto* addr_desc = address->GetDescriptor();
    auto* addr_refl      = address->GetReflection();

    addr_refl->SetString(address, addr_desc->FindFieldByName("street"), "123 Main St");
    addr_refl->SetString(address, addr_desc->FindFieldByName("city"), "Springfield");

    // Serialize and deserialize
    std::string serialized = person->SerializeAsString();
    auto* person2          = helper.newMessage("sample.Person");
    ASSERT_TRUE(person2->ParseFromString(serialized));

    // Verify nested message preserved
    EXPECT_TRUE(util::MessageDifferencer::Equals(*person, *person2));
}
