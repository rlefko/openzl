# OpenZL Protobuf Tools

Tools for compressing Protocol Buffer messages using OpenZL's format-aware compression.

## Overview

The `protobuf_cli` tool provides efficient compression of protobuf messages by decomposing them into typed data streams and applying specialized compression algorithms to each stream type. This achieves better compression ratios than standard protobuf serialization or general-purpose compressors.

## Features

- **Serialize/Deserialize**: Convert between protobuf native format, OpenZL compressed format, and JSON
- **Benchmark**: Compare compression ratios and speeds
- **Train**: Use machine learning to optimize compression for specific message patterns
- **Runtime Schema Loading**: Load .proto or .desc files at runtime (no recompilation needed)
- **Format-Aware Compression**: Separate compression strategies for different field types

## Building

```bash
# Configure with protobuf tools enabled
cmake -B build -DOPENZL_BUILD_PROTOBUF_TOOLS=ON
cmake --build build

# The tool will be built at: build/tools/protobuf/protobuf_cli
```

## Usage

### Compile-Time Schema (Traditional)

1. Replace `tools/protobuf/schema.proto` with your schema
2. Rebuild the tool
3. Run commands

```bash
# Compress protobuf data
./protobuf_cli serialize -i input.pb -o output.zl

# Decompress back to protobuf
./protobuf_cli serialize -i output.zl -t zl -o restored.pb -u proto

# Benchmark compression
./protobuf_cli benchmark -i samples/*.pb
```

### Runtime Schema (New)

Load any .proto or .desc file without recompiling:

```bash
# Using .proto file
./protobuf_cli --proto schema.proto --message_type com.example.MyMessage \
    serialize -i input.pb -o output.zl

# Using pre-compiled descriptor file
./protobuf_cli --descriptor schema.desc --message_type com.example.MyMessage \
    serialize -i input.pb -o output.zl

# With import paths (like protoc --proto_path)
./protobuf_cli --proto schema.proto \
    --proto_path ./protos \
    --proto_path /usr/include \
    --message_type com.example.MyMessage \
    serialize -i input.pb -o output.zl
```

#### Generating Descriptor Files

Create a `.desc` file from `.proto` using protoc:

```bash
protoc --descriptor_set_out=schema.desc \
    --include_imports \
    schema.proto
```

## Commands

### serialize

Convert between formats:

```bash
# Compress to OpenZL format
./protobuf_cli serialize -i input.pb -o output.zl

# Convert to JSON
./protobuf_cli serialize -i input.pb -o output.json -u json

# Decompress from OpenZL
./protobuf_cli serialize -i input.zl -t zl -o output.pb -u proto

# Round-trip verification
./protobuf_cli serialize -i input.pb -o output.zl --check
```

### benchmark

Compare compression performance:

```bash
# Benchmark all files in directory
./protobuf_cli benchmark -i samples/*.pb

# More iterations for accuracy
./protobuf_cli benchmark -i samples/*.pb -n 100
```

Output shows:
- Compression ratio
- Serialization speed (MiB/s)
- Deserialization speed (MiB/s)

### train

Optimize compression for your specific data:

```bash
# Train on sample messages
./protobuf_cli train -i samples/*.pb -o trained.compressor

# Use trained compressor
./protobuf_cli --compressor trained.compressor \
    serialize -i input.pb -o output.zl
```

## CLI Flags

### Global Flags

- `-i, --input <file>`: Input file path (required)
- `-t, --input-protocol <proto|zl>`: Input format (default: proto)
- `-c, --compressor <file>`: Custom trained compressor

**Runtime Schema Flags:**
- `-p, --proto <file>`: Load .proto file at runtime
- `-d, --descriptor <file>`: Load .desc descriptor file
- `--proto_path <dir>`: Add import search path (repeatable)
- `-m, --message_type <name>`: Fully qualified message type name

### serialize Command

- `-o, --output <file>`: Output file path
- `-u, --output-protocol <proto|zl|json>`: Output format (default: zl)
- `-c, --check`: Verify round-trip correctness

### benchmark Command

- `-n, --num-iters <N>`: Iterations per file (default: 10)

### train Command

- `-o, --output <file>`: Output trained compressor file (required)

## Examples

### Example 1: Basic Compression

```bash
# Create test data
echo "syntax = \"proto3\"; message Person { string name = 1; int32 age = 2; }" > person.proto
protoc --descriptor_set_out=person.desc person.proto

# Compress
./protobuf_cli --descriptor person.desc --message_type Person \
    serialize -i person.pb -o person.zl

# Decompress
./protobuf_cli --descriptor person.desc --message_type Person \
    serialize -i person.zl -t zl -o person_restored.pb -u proto
```

### Example 2: Training and Compression

```bash
# Collect sample messages
ls samples/*.pb

# Train compressor
./protobuf_cli --proto schema.proto --message_type MyMessage \
    train -i samples/*.pb -o my_trained.compressor

# Compress with trained compressor
./protobuf_cli --proto schema.proto --message_type MyMessage \
    --compressor my_trained.compressor \
    serialize -i production_data.pb -o compressed.zl

# Benchmark improvement
./protobuf_cli --proto schema.proto --message_type MyMessage \
    benchmark -i production_data.pb

./protobuf_cli --proto schema.proto --message_type MyMessage \
    --compressor my_trained.compressor \
    benchmark -i production_data.pb
```

### Example 3: Schema with Imports

```proto
// main.proto
syntax = "proto3";
import "common/types.proto";

message MyMessage {
    common.Timestamp created = 1;
    string data = 2;
}
```

```bash
# Compile to descriptor (including imports)
protoc --descriptor_set_out=main.desc \
    --include_imports \
    --proto_path=. \
    main.proto

# Use with CLI
./protobuf_cli --descriptor main.desc --message_type MyMessage \
    serialize -i data.pb -o data.zl
```

## How It Works

### Decomposition

Protobuf messages are decomposed into parallel typed streams:

- **Field IDs** (uint32)
- **Field Types** (uint32)
- **Field Lengths** (uint32 for repeated/string fields)
- **Data Streams** by type:
  - int32, int64, uint32, uint64
  - float, double
  - bool, enum
  - string (variable-length)

### Compression Strategy

Each stream is compressed with specialized algorithms:

1. **Clustering**: Groups similar data patterns
2. **ACE (Asymmetric Coder Engine)**: Optimizes entropy coding
3. **Type-specific codecs**: Delta encoding, zigzag, etc.

### Training

Machine learning optimizes:
- Clustering parameters (data partitioning)
- Codec selection per stream type
- Entropy coder parameters

## Performance

Typical compression ratios vs protobuf native:
- **Numeric data**: 2-10x
- **String data**: 1.5-3x
- **Mixed messages**: 2-5x

With training, ratios often improve by 20-50%.

## Troubleshooting

### "Message type not found"

Ensure `--message_type` matches the fully qualified name:

```bash
# Wrong
--message_type MyMessage

# Correct
--message_type com.example.MyMessage
```

### "Failed to parse .proto file"

Check import paths:

```bash
./protobuf_cli --proto my.proto \
    --proto_path /usr/local/include \
    --proto_path ./proto \
    --message_type MyMessage \
    serialize -i data.pb -o data.zl
```

### "Runtime schema loading requires --message_type"

When using `--proto` or `--descriptor`, you must specify `--message_type`:

```bash
# Missing --message_type (ERROR)
./protobuf_cli --proto schema.proto serialize -i data.pb -o data.zl

# Correct
./protobuf_cli --proto schema.proto --message_type MyMessage \
    serialize -i data.pb -o data.zl
```

## Implementation Details

### Runtime vs Compile-Time

**Compile-Time (Traditional)**:
- Schema embedded in binary
- Faster startup (no parsing)
- Requires rebuild for new schemas

**Runtime (New)**:
- Load any schema dynamically
- Slower startup (parse .proto or .desc)
- No rebuild needed

Both use the same compression algorithms and achieve identical results.

### Descriptor File Format

`.desc` files are `FileDescriptorSet` proto messages:

```proto
message FileDescriptorSet {
    repeated FileDescriptorProto file = 1;
}
```

Generate with `protoc --descriptor_set_out=`.

### Backward Compatibility

The CLI automatically detects:
- If no `--proto` or `--descriptor` flag: use compile-time schema
- If runtime flags present: use dynamic loading

This maintains compatibility with existing workflows.

## See Also

- [OpenZL Documentation](https://facebook.github.io/openzl)
- [Protocol Buffers Documentation](https://protobuf.dev)
- [OpenZL Blog Post](https://engineering.fb.com/2025/10/06/developer-tools/openzl-open-source-format-aware-compression-framework/)
- [OpenZL Whitepaper](https://arxiv.org/abs/2510.03203)
