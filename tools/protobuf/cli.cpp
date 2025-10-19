// Copyright (c) Meta Platforms, Inc. and affiliates.
#include <google/protobuf/message.h>
#include <google/protobuf/reflection.h>
#include <google/protobuf/util/json_util.h>
#include <google/protobuf/util/message_differencer.h>
#include <filesystem>
#include <iomanip>
#include "custom_parsers/dependency_registration.h"
#include "openzl/common/assertion.h"
#include "openzl/common/logging.h"
#include "tools/arg/arg_parser.h"
#include "tools/io/InputFile.h"
#include "tools/io/InputSet.h"
#include "tools/io/InputSetBuilder.h"
#include "tools/io/OutputFile.h"
#include "tools/protobuf/DescriptorLoader.h"
#include "tools/protobuf/DynamicMessageHelper.h"
#include "tools/protobuf/ProtoDeserializer.h"
#include "tools/protobuf/ProtoSerializer.h"
#ifdef OPENZL_BUCK_BUILD
#    include "data_compression/experimental/zstrong/tools/protobuf/schema.pb.h"
#else
#    include "tools/protobuf/schema.pb.h"
#endif
#include "tools/training/train.h"
#include "tools/training/train_params.h"

namespace openzl {
namespace protobuf {
namespace {
using MessageDifferencer = google::protobuf::util::MessageDifferencer;
using JsonPrintOptions   = google::protobuf::util::JsonPrintOptions;
using JsonParseOptions   = google::protobuf::util::JsonParseOptions;
using nano               = std::chrono::nanoseconds;

std::string kInput       = "input";
std::string kOutput      = "output";
std::string kInputType   = "input-protocol";
std::string kOutputType  = "output-protocol";
std::string kCheck       = "check";
std::string kNumIters    = "num-iters";
std::string kCompressor  = "compressor";
std::string kProto       = "proto";
std::string kDescriptor  = "descriptor";
std::string kProtoPath   = "proto_path";
std::string kMessageType = "message_type";

enum Cmd : int {
    UNSPECIFIED = 0,
    SERIALIZE   = 1,
    BENCHMARK   = 2,
    TRAIN       = 3,
};

enum Protocol {
    Proto = 0,
    ZL    = 1,
    JSON  = 2,
};

Protocol parseProtocol(const std::string& protocol)
{
    if (protocol == "proto") {
        return Protocol::Proto;
    } else if (protocol == "zl") {
        return Protocol::ZL;
    } else if (protocol == "json") {
        return Protocol::JSON;
    } else {
        throw std::runtime_error("Unrecognized protocol: " + protocol);
    }
}

std::string toString(Protocol protocol)
{
    switch (protocol) {
        case Protocol::Proto:
            return "proto";
        case Protocol::ZL:
            return "zl";
        case Protocol::JSON:
            return "json";
    }
    throw std::runtime_error("Invalid protocol!");
}

std::string ext(Protocol protocol)
{
    switch (protocol) {
        case Protocol::Proto:
            return "pb";
        case Protocol::ZL:
            return "zl";
        case Protocol::JSON:
            return "json";
    }
    throw std::runtime_error("Invalid protocol!");
}

std::string serialize(
        const google::protobuf::Message& obj,
        Protocol protocol,
        ProtoSerializer& serializer)
{
    std::string serialized;
    if (protocol == Protocol::Proto) {
        serialized = obj.SerializeAsString();
    } else if (protocol == Protocol::ZL) {
        serialized = serializer.serialize(obj);
    } else if (protocol == Protocol::JSON) {
        auto status = google::protobuf::util::MessageToJsonString(
                obj, &serialized, JsonPrintOptions());
        ZL_REQUIRE(
                status.ok(),
                "Failed to serialize to JSON: %s",
                status.message());
    }
    return serialized;
}

void deserialize(
        const std::string& serialized,
        Protocol protocol,
        ProtoDeserializer& deserializer,
        google::protobuf::Message& obj)
{
    if (protocol == Protocol::Proto) {
        obj.ParseFromString(serialized);
    } else if (protocol == Protocol::ZL) {
        deserializer.deserialize(serialized, obj);
    } else if (protocol == Protocol::JSON) {
        auto status = google::protobuf::util::JsonStringToMessage(
                serialized, &obj, JsonParseOptions());
        ZL_REQUIRE(status.ok(), "Failed to parse JSON: %s", status.message());
    }
}

/**
 * @brief This class is used to store the global arguments passed to the CLI
 * tool.
 */
class Args {
   public:
    explicit Args(openzl::arg::ParsedArgs& args)
    {
        inputs = tools::io::InputSetBuilder(false)
                         .add_path(args.globalRequiredFlag(kInput))
                         .build();
        inputType =
                parseProtocol(args.globalFlag(kInputType).value_or("proto"));

        // Handle runtime schema loading
        if (args.globalHasFlag(kProto) || args.globalHasFlag(kDescriptor)) {
            useDynamicSchema = true;

            // Load descriptor
            DescriptorLoader loader;

            // Add proto path if specified (single path for now)
            if (args.globalHasFlag(kProtoPath)) {
                loader.addProtoPath(args.globalRequiredFlag(kProtoPath));
            }
            // Always add current directory
            loader.addProtoPath(".");

            // Load from .proto or .desc file
            std::unique_ptr<google::protobuf::DescriptorPool> pool;
            if (args.globalHasFlag(kProto)) {
                auto proto_file = args.globalRequiredFlag(kProto);
                ZL_LOG(ALWAYS, "Loading .proto file: %s", proto_file.c_str());
                pool = loader.loadProtoFile(proto_file);
            } else {
                auto desc_file = args.globalRequiredFlag(kDescriptor);
                ZL_LOG(ALWAYS,
                       "Loading descriptor file: %s",
                       desc_file.c_str());
                pool = loader.loadDescriptorFile(desc_file);
            }

            // Create message helper
            messageHelper = std::make_unique<DynamicMessageHelper>(
                    std::move(pool));

            // Get message type name
            if (!args.globalHasFlag(kMessageType)) {
                throw std::runtime_error(
                        "Runtime schema loading requires --message_type flag");
            }
            messageTypeName = args.globalRequiredFlag(kMessageType);
        } else {
            useDynamicSchema = false;
        }

        if (args.globalHasFlag(kCompressor)) {
            auto file = std::make_unique<tools::io::InputFile>(
                    args.globalRequiredFlag(kCompressor));
            Compressor compressor;
            compressor.deserialize(file->contents());
            serializer.setCompressor(std::move(compressor));
        }
    };

    // Create a new message instance (dynamic or static)
    std::unique_ptr<google::protobuf::Message> newMessage()
    {
        if (useDynamicSchema) {
            // Return raw pointer wrapped in unique_ptr (don't take ownership
            // from helper)
            auto* msg = messageHelper->newMessage(messageTypeName);
            // Create a copy since we don't own the message from helper
            return std::unique_ptr<google::protobuf::Message>(
                    msg->New());
        } else {
            // Use compile-time Schema
            return std::make_unique<Schema>();
        }
    }

    std::unique_ptr<tools::io::InputSet> inputs;
    Protocol inputType;
    ProtoSerializer serializer;
    ProtoDeserializer deserializer;

    // Runtime schema support
    bool useDynamicSchema = false;
    std::unique_ptr<DynamicMessageHelper> messageHelper;
    std::string messageTypeName;
};

class BenchmarkArgs : public Args {
   public:
    explicit BenchmarkArgs(openzl::arg::ParsedArgs& args) : Args(args)
    {
        if (args.cmdHasFlag(Cmd::BENCHMARK, kNumIters)) {
            numIters =
                    std::stoi(args.cmdFlag(Cmd::BENCHMARK, kNumIters).value());
        }
    }

    size_t numIters = 10;
};

class SerializeArgs : public Args {
   public:
    explicit SerializeArgs(openzl::arg::ParsedArgs& args) : Args(args)
    {
        outputType = parseProtocol(
                args.cmdFlag(Cmd::SERIALIZE, kOutputType).value_or("zl"));

        check  = args.cmdHasFlag(Cmd::SERIALIZE, kCheck);
        output = args.cmdFlag(Cmd::SERIALIZE, kOutput);
    }

    Protocol outputType;
    bool check;
    std::optional<std::string> output;
};

class TrainArgs : public Args {
   public:
    explicit TrainArgs(openzl::arg::ParsedArgs& args) : Args(args)
    {
        output = std::make_unique<tools::io::OutputFile>(
                args.cmdRequiredFlag(Cmd::TRAIN, kOutput));
    }
    std::unique_ptr<tools::io::OutputFile> output;
};

void updateResults(
        size_t iter_count,
        const std::array<size_t, 2>& serialized_size,
        const std::array<nano, 2>& cdur,
        const std::array<nano, 2>& ddur)
{
    constexpr size_t BYTES_TO_MiB = 1024 * 1024;

    const auto uncompressed_size = serialized_size[Protocol::Proto];

    for (auto protocol : { Protocol::Proto, Protocol::ZL }) {
        const auto ratio = static_cast<double>(uncompressed_size)
                / serialized_size[protocol];

        const auto cmicros =
                std::chrono::duration<double, std::micro>(cdur[protocol]);
        const auto dmicros =
                std::chrono::duration<double, std::micro>(ddur[protocol]);

        const auto cmibps = (uncompressed_size * iter_count * 1000 * 1000.0)
                / (cmicros.count() * BYTES_TO_MiB);
        const auto dmibps = (uncompressed_size * iter_count * 1000 * 1000.0)
                / (dmicros.count() * BYTES_TO_MiB);

        std::cout << toString(protocol) << ": " << uncompressed_size << " -> "
                  << serialized_size[protocol] << " (" << std::setprecision(2)
                  << std::fixed << ratio << "),  " << cmibps << " MiB/s  "
                  << dmibps << " MiB/s\n";
    }
    std::cout << std::flush;
}

int handleBenchmark(BenchmarkArgs args)
{
    std::array<size_t, 2> serialized_size = { 0, 0 };
    std::array<nano, 2> cdur              = { nano::zero(), nano::zero() };
    std::array<nano, 2> ddur              = { nano::zero(), nano::zero() };

    size_t total_inputs = 0;
    for (auto& input : *args.inputs) {
        total_inputs++;
        // Deserialize object with the input protocol
        const auto contents = std::string(input->contents());
        auto obj            = args.newMessage();
        deserialize(contents, args.inputType, args.deserializer, *obj);

        for (auto protocol : { Protocol::Proto, Protocol::ZL }) {
            // Get the serialized size of the object with the chosen
            // protocol
            auto serialized = serialize(*obj, protocol, args.serializer);

            auto deserialized = args.newMessage();
            deserialize(serialized, protocol, args.deserializer, *deserialized);
            serialized_size[protocol] += serialized.size();

            // Check if the round trip is correct
            ZL_REQUIRE(
                    MessageDifferencer::Equivalent(*obj, *deserialized),
                    "Round trip check failed!");

            // Benchmark serialization and deserialization speeds
            const auto serialization_start = std::chrono::steady_clock::now();
            for (size_t n = 0; n < args.numIters; ++n) {
                auto val = serialize(*deserialized, protocol, args.serializer);
            }
            const auto serialization_end     = std::chrono::steady_clock::now();
            const auto deserialization_start = std::chrono::steady_clock::now();
            for (size_t n = 0; n < args.numIters; ++n) {
                auto temp_msg = args.newMessage();
                deserialize(serialized, protocol, args.deserializer, *temp_msg);
            }
            const auto deserialization_end = std::chrono::steady_clock::now();
            cdur[protocol] += serialization_end - serialization_start;
            ddur[protocol] += deserialization_end - deserialization_start;
        }
        updateResults(args.numIters, serialized_size, cdur, ddur);
    }
    std::cout << std::endl;

    if (total_inputs == 0) {
        throw std::runtime_error("No samples found in inputs");
    }
    return 0;
}

int handleSerialize(SerializeArgs args)
{
    for (auto& input : *args.inputs) {
        const std::string contents = std::string(std::move(input->contents()));

        // Deserialize and serialize the protobuf object with the chosen
        // protocol
        auto obj = args.newMessage();
        deserialize(contents, args.inputType, args.deserializer, *obj);
        auto serialized = serialize(*obj, args.outputType, args.serializer);
        ZL_LOG(ALWAYS, "Serialized to %d bytes!", serialized.size());

        // Check if the round trip is correct
        if (args.check) {
            auto deserialized = args.newMessage();
            deserialize(serialized, args.outputType, args.deserializer, *deserialized);
            ZL_REQUIRE(
                    MessageDifferencer::Equivalent(*obj, *deserialized),
                    "Round trip check failed!");
            ZL_LOG(ALWAYS, "Round trip check passed!");
        };

        // Write the serialized object to a file
        std::filesystem::path path;
        if (!args.output) {
            path = std::filesystem::path(input->name());
            path.replace_extension(ext(args.outputType));
        } else {
            path = std::filesystem::path(args.output.value());
        }
        std::make_unique<tools::io::OutputFile>(path)->write(serialized);
    }
    return 0;
}

int handleTrain(TrainArgs args)
{
    std::vector<std::unique_ptr<google::protobuf::Message>> messages;
    for (auto& input : *args.inputs) {
        const auto contents = std::string(input->contents());
        auto msg            = args.newMessage();
        deserialize(contents, args.inputType, args.deserializer, *msg);
        messages.push_back(std::move(msg));
    }

    std::vector<training::MultiInput> samples(messages.size());
    for (size_t i = 0; i < messages.size(); i++) {
        samples[i] = training::MultiInput(
                args.serializer.getTrainingInputs(*messages[i]));
    }

    auto compressor = args.serializer.getCompressor();

    auto params = training::TrainParams();
    params.compressorGenFunc =
            openzl::custom_parsers::createCompressorFromSerialized;

    auto serialized = training::train(samples, *compressor, params)[0];

    ZL_LOG(ALWAYS,
           "Writing trained compressor to %s",
           std::string(args.output->name()).c_str());
    args.output->write(*serialized);

    return 0;
}
} // namespace
} // namespace protobuf
} // namespace openzl

using namespace openzl::protobuf;
/**
 * @brief This CLI tool can be used to convert between protobuf default
 * serialization and OpenZL serialization for protobuf messages.
 */
int main(int argc, char** argv)
{
    openzl::arg::ArgParser parser;

    // global flags
    parser.addGlobalFlag(kInput, 'i', true, "The input protobuf file");
    parser.addGlobalFlag(
            kInputType,
            't',
            true,
            "The input protocol used. Must be one of: proto, zl");
    parser.addGlobalFlag(
            kCompressor,
            'c',
            true,
            "An optional compressor to use for the ZL protocol.");

    // Runtime schema flags
    parser.addGlobalFlag(
            kProto,
            'p',
            true,
            "Load .proto file at runtime (requires --message_type)");
    parser.addGlobalFlag(
            kDescriptor,
            'd',
            true,
            "Load .desc descriptor file at runtime (requires --message_type)");
    parser.addGlobalFlag(
            kProtoPath,
            0,
            true,
            "Add search path for .proto imports (like protoc --proto_path)");
    parser.addGlobalFlag(
            kMessageType,
            'm',
            true,
            "Fully qualified message type name (required with --proto or "
            "--descriptor)");

    // serialize
    parser.addCommand(Cmd::SERIALIZE, "serialize", 's');
    parser.addCommandFlag(
            Cmd::SERIALIZE, kOutput, 'o', true, "The output protobuf file");
    parser.addCommandFlag(
            Cmd::SERIALIZE,
            kOutputType,
            'u',
            true,
            "The output protocol used. Must be one of: proto, zl");
    parser.addCommandFlag(
            Cmd::SERIALIZE,
            kCheck,
            'c',
            false,
            "Check if serialization round trip is correct.");

    // benchmark
    parser.addCommand(Cmd::BENCHMARK, "benchmark", 'b');
    parser.addCommandFlag(
            Cmd::BENCHMARK,
            kNumIters,
            'n',
            true,
            "The number of iterations to run for each file.");

    // train
    parser.addCommand(Cmd::TRAIN, "train", 't');
    parser.addCommandFlag(
            Cmd::TRAIN,
            kOutput,
            'o',
            true,
            "The output trained compressor file");

    auto args = parser.parse(argc, argv);

    switch (args.chosenCmd()) {
        case Cmd::SERIALIZE: {
            return openzl::protobuf::handleSerialize(SerializeArgs(args));
        }
        case Cmd::BENCHMARK: {
            return openzl::protobuf::handleBenchmark(BenchmarkArgs(args));
        }
        case Cmd::TRAIN: {
            return openzl::protobuf::handleTrain(TrainArgs(args));
        }
        default: {
            ZL_LOG(ALWAYS, "No command specified!");
            return 1;
        }
    }

    return 1;
}
