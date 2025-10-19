// Copyright (c) Meta Platforms, Inc. and affiliates.
#pragma once

#include <google/protobuf/descriptor.h>
#include <google/protobuf/dynamic_message.h>
#include <google/protobuf/message.h>
#include <memory>
#include <string>

namespace openzl {
namespace protobuf {

/**
 * Helper class for working with DynamicMessage instances.
 *
 * Manages the lifecycle of DescriptorPool and DynamicMessageFactory,
 * and provides utilities for creating and managing dynamic messages.
 *
 * Example usage:
 *
 * DynamicMessageHelper helper(std::move(descriptor_pool));
 * auto* message = helper.newMessage("com.example.MyMessage");
 * // ... use message ...
 * // helper owns the message, will clean up on destruction
 */
class DynamicMessageHelper {
   public:
    /**
     * Constructor takes ownership of a DescriptorPool
     */
    explicit DynamicMessageHelper(
            std::unique_ptr<google::protobuf::DescriptorPool> pool);

    ~DynamicMessageHelper();

    // Non-copyable, movable
    DynamicMessageHelper(const DynamicMessageHelper&) = delete;
    DynamicMessageHelper& operator=(const DynamicMessageHelper&) = delete;
    DynamicMessageHelper(DynamicMessageHelper&&) noexcept;
    DynamicMessageHelper& operator=(DynamicMessageHelper&&) noexcept;

    /**
     * Create a new dynamic message of the specified type.
     * The returned pointer is owned by this helper and will be
     * deleted when the helper is destroyed.
     *
     * @param message_type_name Fully qualified message type name
     * @return Pointer to the new message (owned by helper)
     */
    google::protobuf::Message* newMessage(const std::string& message_type_name);

    /**
     * Get the message descriptor for a type name.
     *
     * @param message_type_name Fully qualified message type name
     * @return Pointer to the descriptor, or nullptr if not found
     */
    const google::protobuf::Descriptor* getDescriptor(
            const std::string& message_type_name) const;

    /**
     * List all message types available in the descriptor pool.
     *
     * @return Vector of fully qualified message type names
     */
    std::vector<std::string> listMessageTypes() const;

    /**
     * Get the descriptor pool (const access)
     */
    const google::protobuf::DescriptorPool* pool() const
    {
        return pool_.get();
    }

    /**
     * Parse binary protobuf data into a message.
     *
     * @param message_type_name Fully qualified message type name
     * @param data Binary protobuf data
     * @return Pointer to the parsed message (owned by helper)
     */
    google::protobuf::Message* parseMessage(
            const std::string& message_type_name,
            const std::string& data);

   private:
    std::unique_ptr<google::protobuf::DescriptorPool> pool_;
    std::unique_ptr<google::protobuf::DynamicMessageFactory> factory_;
    std::vector<std::unique_ptr<google::protobuf::Message>> owned_messages_;
};

} // namespace protobuf
} // namespace openzl
