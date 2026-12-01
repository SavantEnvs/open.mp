// Fuzz harness: open.mp NetCode RPC/packet deserializers (Shared/NetCode/*.hpp) over
// NetworkBitStream (Shared/Network/bitstream.cpp + Encoding/ Huffman string decompression).
// These are the structs the server's network layer reads client->server RPC/sync bodies into.
// Input: byte 0..1 (little endian) selects the struct, the rest is the packet body.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <utility>
#include <vector>
#include <netcode.hpp>

namespace {
template <typename T>
void readOne(unsigned char* data, unsigned int len)
{
	NetworkBitStream bs(data, len, false);
	T pkt;
	pkt.read(bs);
}

typedef void (*ReadFn)(unsigned char*, unsigned int);

// Every NetCode struct with a non-trivial read(NetworkBitStream&) (generated list).
template <typename T, typename = void>
struct Readable : std::false_type { };
template <typename T>
struct Readable<T, std::void_t<decltype(std::declval<T&>().read(std::declval<NetworkBitStream&>()))>>
	: std::is_default_constructible<T> { };

template <typename... Ts>
std::vector<ReadFn> makeReaders()
{
	std::vector<ReadFn> v;
	(void)std::initializer_list<int> { ([&] { if constexpr (Readable<Ts>::value) v.push_back(&readOne<Ts>); }(), 0)... };
	return v;
}

const std::vector<ReadFn> kReaders = makeReaders<
#include "netcode_table.inc"
	>();
const size_t kNumReaders = kReaders.size();
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
	if (size < 2)
		return -1;
	size_t idx = (size_t(data[0]) | (size_t(data[1]) << 8)) % kNumReaders;
	std::vector<unsigned char> body(data + 2, data + size);
	kReaders[idx](body.empty() ? nullptr : body.data(), (unsigned int)body.size());
	return 0;
}
