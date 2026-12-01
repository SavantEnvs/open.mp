// Logging-only ICore for harnesses that link a piece of open.mp which only needs the core to log
// (the real Core lives in Server/Source and needs the whole server). Every other method aborts:
// reaching one means the harness drives code it does not model.
#pragma once
#include <cstdarg>
#include <cstdlib>
#include <sdk.hpp>

// A configuration with no options set and no bans (every option lookup misses, as on a server
// started without config.json); harness code that needs a value sets it explicitly.
struct EmptyConfig final : public IConfig {
	const StringView getString(StringView) const override { return StringView(); }
	int* getInt(StringView) override { return nullptr; }
	float* getFloat(StringView) override { return nullptr; }
	size_t getStrings(StringView, Span<StringView>) const override { return 0; }
	size_t getStringsCount(StringView) const override { return 0; }
	ConfigOptionType getType(StringView) const override { return ConfigOptionType_None; }
	size_t getBansCount() const override { return 0; }
	const BanEntry& getBan(size_t) const override { abort(); }
	void addBan(const BanEntry&) override { }
	void removeBan(size_t) override { }
	void removeBan(const BanEntry&) override { }
	void writeBans() override { }
	void reloadBans() override { }
	void clearBans() override { }
	bool isBanned(const BanEntry&) const override { return false; }
	Pair<bool, StringView> getNameFromAlias(StringView) const override { return { false, StringView() }; }
	void enumOptions(OptionEnumeratorCallback&) const override { }
	bool* getBool(StringView) override { return nullptr; }
};

struct LogCore final : public ICore {
	EmptyConfig config;
	[[noreturn]] static void no() { abort(); }
	void printLn(const char*, ...) override { }
	void vprintLn(const char*, va_list) override { }
	void logLn(LogLevel, const char*, ...) override { }
	void vlogLn(LogLevel, const char*, va_list) override { }
	void printLnU8(const char*, ...) override { }
	void vprintLnU8(const char*, va_list) override { }
	void logLnU8(LogLevel, const char*, ...) override { }
	void vlogLnU8(LogLevel, const char*, va_list) override { }
	SemanticVersion getVersion() const override { no(); }
	int getNetworkBitStreamVersion() const override { no(); }
	IPlayerPool& getPlayers() override { no(); }
	IEventDispatcher<CoreEventHandler>& getEventDispatcher() override { no(); }
	IConfig& getConfig() override { return config; }
	const FlatPtrHashSet<INetwork>& getNetworks() override { no(); }
	unsigned getTickCount() const override { no(); }
	void setGravity(float) override { no(); }
	float getGravity() const override { no(); }
	void setWeather(int) override { no(); }
	void setWorldTime(Hours) override { no(); }
	void useStuntBonuses(bool) override { no(); }
	void setData(SettableCoreDataType, StringView) override { no(); }
	void setThreadSleep(Microseconds) override { no(); }
	void useDynTicks(const bool) override { no(); }
	void resetAll() override { no(); }
	void reloadAll() override { no(); }
	StringView getWeaponName(PlayerWeapon) override { no(); }
	void connectBot(StringView, StringView) override { no(); }
	void requestHTTP(HTTPResponseHandler*, HTTPRequestType, StringView, StringView) override { no(); }
	unsigned tickRate() const override { no(); }
	bool sha256(StringView, StringView, StaticArray<char, 64 + 1>&) const override { no(); }
	StringView getVersionHash() const override { no(); }
	void requestHTTP4(HTTPResponseHandler*, HTTPRequestType, StringView, StringView) override { no(); }
};
