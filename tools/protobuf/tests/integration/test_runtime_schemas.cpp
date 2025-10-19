// Copyright (c) Meta Platforms, Inc. and affiliates.
#include <gtest/gtest.h>
#include <fstream>
#include <google/protobuf/util/message_differencer.h>
#include "tools/protobuf/DescriptorLoader.h"
#include "tools/protobuf/DynamicMessageHelper.h"
#include "tools/protobuf/ProtoDeserializer.h"
#include "tools/protobuf/ProtoSerializer.h"
#include "tools/protobuf/tests/integration/sample_person.pb.h"
#include "tools/protobuf/tests/integration/sample_sensor.pb.h"

using namespace openzl::protobuf;
using namespace google::protobuf;

namespace {

// Helper to create test Person message
sample::Person createTestPerson()
{
    sample::Person person;
    person.set_name("Test User");
    person.set_age(42);
    person.set_email("test@example.com");
    person.add_phone_numbers("555-1234");
    person.add_phone_numbers("555-5678");

    auto* address = person.mutable_address();
    address->set_street("123 Test St");
    address->set_city("Test City");
    address->set_state("TS");
    address->set_zip_code("12345");

    return person;
}

// Helper to create test SensorData message
sensor::SensorData createTestSensorData()
{
    sensor::SensorData data;
    data.set_location("Building A, Floor 3");

    for (int i = 0; i < 10; ++i) {
        auto* reading = data.add_readings();
        reading->set_temperature(20.0 + i * 0.5);
        reading->set_humidity(45.0 + i * 0.3);
        reading->set_pressure(1013.25 + i * 0.1);
        reading->set_timestamp_ms(1000000 + i * 1000);
        reading->set_sensor_id("SENSOR_" + std::to_string(i));
    }

    return data;
}

} // namespace

TEST(RuntimeSchemaIntegration, PersonRoundTrip)
{
    // Load schema at runtime
    DescriptorLoader loader;
    loader.addProtoPath("tools/protobuf/tests/integration");
    auto pool = loader.loadProtoFile("sample_person.proto");

    DynamicMessageHelper helper(std::move(pool));

    // Create test data
    auto static_person = createTestPerson();

    // Serialize with static schema
    ProtoSerializer serializer;
    std::string zl_data = serializer.serialize(static_person);

    // Deserialize into dynamic message
    auto* dynamic_person = helper.newMessage("sample.Person");
    ProtoDeserializer deserializer;
    deserializer.deserialize(zl_data, *dynamic_person);

    // Verify equivalence
    EXPECT_TRUE(
            util::MessageDifferencer::Equals(static_person, *dynamic_person));

    // Re-serialize dynamic message
    std::string zl_data2 = serializer.serialize(*dynamic_person);

    // Deserialize back to static
    sample::Person static_person2;
    deserializer.deserialize(zl_data2, static_person2);

    EXPECT_TRUE(
            util::MessageDifferencer::Equals(static_person, static_person2));
}

TEST(RuntimeSchemaIntegration, SensorDataRoundTrip)
{
    // Load schema at runtime
    DescriptorLoader loader;
    loader.addProtoPath("tools/protobuf/tests/integration");
    auto pool = loader.loadProtoFile("sample_sensor.proto");

    DynamicMessageHelper helper(std::move(pool));

    // Create test data
    auto static_data = createTestSensorData();

    // Serialize with static schema
    ProtoSerializer serializer;
    std::string zl_data = serializer.serialize(static_data);

    // Deserialize into dynamic message
    auto* dynamic_data = helper.newMessage("sensor.SensorData");
    ProtoDeserializer deserializer;
    deserializer.deserialize(zl_data, *dynamic_data);

    // Verify equivalence
    EXPECT_TRUE(util::MessageDifferencer::Equals(static_data, *dynamic_data));
}

TEST(RuntimeSchemaIntegration, DescriptorFileLoad)
{
    // Create descriptor file from static schema
    google::protobuf::FileDescriptorSet file_desc_set;
    const auto* file_desc =
            sample::Person::descriptor()->file();
    file_desc->CopyTo(file_desc_set.add_file());

    std::string desc_file = "/tmp/test_runtime_person.desc";
    std::ofstream ofs(desc_file, std::ios::binary);
    file_desc_set.SerializeToOstream(&ofs);
    ofs.close();

    // Load from descriptor file
    DescriptorLoader loader;
    auto pool = loader.loadDescriptorFile(desc_file);

    DynamicMessageHelper helper(std::move(pool));

    // Test round trip
    auto static_person = createTestPerson();

    ProtoSerializer serializer;
    ProtoDeserializer deserializer;

    std::string zl_data = serializer.serialize(static_person);

    auto* dynamic_person = helper.newMessage("sample.Person");
    deserializer.deserialize(zl_data, *dynamic_person);

    EXPECT_TRUE(
            util::MessageDifferencer::Equals(static_person, *dynamic_person));
}

TEST(RuntimeSchemaIntegration, TrainingWithDynamicMessages)
{
    // Load schema
    DescriptorLoader loader;
    loader.addProtoPath("tools/protobuf/tests/integration");
    auto pool = loader.loadProtoFile("sample_person.proto");

    DynamicMessageHelper helper(std::move(pool));

    // Create multiple test samples
    std::vector<std::unique_ptr<Message>> messages;
    for (int i = 0; i < 5; ++i) {
        auto* msg  = helper.newMessage("sample.Person");
        auto* refl = msg->GetReflection();
        const auto* desc = msg->GetDescriptor();

        refl->SetString(
                msg,
                desc->FindFieldByName("name"),
                "Person " + std::to_string(i));
        refl->SetInt32(msg, desc->FindFieldByName("age"), 20 + i);

        messages.push_back(std::unique_ptr<Message>(msg->New()));
        messages.back()->CopyFrom(*msg);
    }

    // Get training inputs
    ProtoSerializer serializer;
    std::vector<std::vector<openzl::Input>> training_samples;
    for (const auto& msg : messages) {
        training_samples.push_back(serializer.getTrainingInputs(*msg));
    }

    // Verify we got training inputs
    EXPECT_EQ(training_samples.size(), 5);
    EXPECT_GT(training_samples[0].size(), 0);
}

TEST(RuntimeSchemaIntegration, CompressionRatioComparison)
{
    // Compare static vs dynamic schema compression
    auto static_person = createTestPerson();

    // Static schema compression
    ProtoSerializer static_serializer;
    std::string static_zl = static_serializer.serialize(static_person);
    std::string static_pb = static_person.SerializeAsString();

    // Dynamic schema compression
    DescriptorLoader loader;
    loader.addProtoPath("tools/protobuf/tests/integration");
    auto pool = loader.loadProtoFile("sample_person.proto");
    DynamicMessageHelper helper(std::move(pool));

    auto* dynamic_person = helper.newMessage("sample.Person");
    dynamic_person->ParseFromString(static_pb);

    ProtoSerializer dynamic_serializer;
    std::string dynamic_zl = dynamic_serializer.serialize(*dynamic_person);

    // Both should produce same compressed size (same algorithm)
    EXPECT_EQ(static_zl.size(), dynamic_zl.size());

    // Compressed should be smaller than protobuf native
    EXPECT_LE(static_zl.size(), static_pb.size());
}
