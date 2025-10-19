// Copyright (c) Meta Platforms, Inc. and affiliates.
#include "tools/protobuf/DynamicMessageHelper.h"
#include <google/protobuf/descriptor.h>
#include <google/protobuf/dynamic_message.h>
#include <stdexcept>

namespace openzl {
namespace protobuf {

DynamicMessageHelper::DynamicMessageHelper(
        std::unique_ptr<google::protobuf::DescriptorPool> pool)
    : pool_(std::move(pool)),
      factory_(std::make_unique<google::protobuf::DynamicMessageFactory>(
              pool_.get()))
{
}

DynamicMessageHelper::~DynamicMessageHelper() = default;

DynamicMessageHelper::DynamicMessageHelper(DynamicMessageHelper&&) noexcept =
        default;

DynamicMessageHelper& DynamicMessageHelper::
operator=(DynamicMessageHelper&&) noexcept = default;

google::protobuf::Message* DynamicMessageHelper::newMessage(
        const std::string& message_type_name)
{
    const auto* descriptor = getDescriptor(message_type_name);
    if (descriptor == nullptr) {
        throw std::runtime_error(
                "Message type not found: " + message_type_name);
    }

    const auto* prototype = factory_->GetPrototype(descriptor);
    if (prototype == nullptr) {
        throw std::runtime_error(
                "Failed to get prototype for: " + message_type_name);
    }

    auto message = std::unique_ptr<google::protobuf::Message>(prototype->New());
    auto* message_ptr = message.get();
    owned_messages_.push_back(std::move(message));

    return message_ptr;
}

const google::protobuf::Descriptor* DynamicMessageHelper::getDescriptor(
        const std::string& message_type_name) const
{
    return pool_->FindMessageTypeByName(message_type_name);
}

std::vector<std::string> DynamicMessageHelper::listMessageTypes() const
{
    std::vector<std::string> types;

    // Iterate through all files in the pool
    std::vector<const google::protobuf::FileDescriptor*> files;

    // Get all files from the pool
    // Note: DescriptorPool doesn't provide a direct way to iterate all files,
    // so we need to track them during loading or use internal pool state
    // For now, we'll iterate through files we know about

    // This is a limitation - we can't easily enumerate all files in a pool
    // Users should specify the message type explicitly or we pick the first one

    return types;
}

google::protobuf::Message* DynamicMessageHelper::parseMessage(
        const std::string& message_type_name,
        const std::string& data)
{
    auto* message = newMessage(message_type_name);

    if (!message->ParseFromString(data)) {
        throw std::runtime_error(
                "Failed to parse message of type: " + message_type_name);
    }

    return message;
}

} // namespace protobuf
} // namespace openzl
