// Optional chat side channel. Legacy decoders ignore the reserved kind. Only
// the owner can advertise it and only peers acknowledging this scope get data.
// All methods except the three public entry points run under Channel::mutex_.
namespace {
using namespace std::chrono_literals;
enum class SignalKind : std::uint8_t { Offer = 1, Ack, Edit, Snapshot };
constexpr auto renew = 1500ms;
constexpr auto expire = 4s;
constexpr auto throttle = 250ms;

Bytes signal_header(SignalKind kind, Id room, Id epoch, bool race) {
    Bytes out(magic.begin(), magic.end());
    out.push_back(0x74);
    out.push_back(1);
    out.push_back(static_cast<std::uint8_t>(kind));
    put(out, room);
    put(out, epoch);
    out.push_back(race);
    return out;
}
} // namespace

bool Channel::eligible(Id peer) const {
    const auto* m = member(peer);
    return m && peer && peer != context_.local && valid_text(m->name, 24) &&
           std::find(typing_.excluded.begin(), typing_.excluded.end(), peer) == typing_.excluded.end();
}

void Channel::typing_scope(bool race, std::span<const Id> unavailable) {
    std::lock_guard lock(mutex_);
    if (!enabled_ || !known_ || !context_.active || unavailable.size() > MaximumMembers ||
        std::find(unavailable.begin(), unavailable.end(), context_.local) != unavailable.end()) {
        typing_ = {};
        return;
    }
    if (typing_.available && typing_.race == race &&
        std::equal(unavailable.begin(), unavailable.end(), typing_.excluded.begin(), typing_.excluded.end()))
        return;
    typing_ = {};
    typing_.available = true;
    typing_.race = race;
    typing_.excluded.assign(unavailable.begin(), unavailable.end());
    if (context_.local == context_.host)
        typing_.epoch = std::max<Id>(1, Id(Clock::now().time_since_epoch().count()));
}

void Channel::editing(bool active, Clock::time_point now) {
    std::lock_guard lock(mutex_);
    if (!typing_.available)
        return;
    if (active != (typing_.local_until != Clock::time_point{}))
        ++typing_.revision;
    typing_.local_until = active ? now + expire : Clock::time_point{};
}

void Channel::clear_typist(Id peer) {
    if (peer == context_.local) {
        if (typing_.local_until != Clock::time_point{})
            ++typing_.revision;
        typing_.local_until = {};
    } else if (const auto it = typing_.peers.find(peer);
               it != typing_.peers.end() && it->second.until != Clock::time_point{}) {
        it->second.until = {};
        ++typing_.revision;
    }
}

std::vector<Member> Channel::typists(Clock::time_point now) const {
    std::lock_guard lock(mutex_);
    std::vector<Member> result;
    if (typing_.available && enabled_)
        for (const auto& [id, state] : typing_.peers)
            if (state.until > now && eligible(id))
                result.push_back(*member(id));
    return result;
}

bool Channel::receive_typing(Id source, std::span<const std::uint8_t> bytes, Clock::time_point now) {
    if (!typing_.available || !enabled_ || !eligible(source) || bytes.size() < 26 ||
        bytes.size() > 35 + MaximumMembers * 9 || !std::equal(magic.begin(), magic.end(), bytes.begin()))
        return false;
    const bool host = context_.local == context_.host;
    Reader r{bytes};
    if (r.number(1) != 0x74 || r.number(1) != 1)
        return false;
    const auto kind = static_cast<SignalKind>(r.number(1));
    if (r.number() != context_.room)
        return false;
    const auto epoch = r.number();
    if (!epoch || r.number(1) != static_cast<Id>(typing_.race))
        return false;
    auto& sender = typing_.peers[source];
    if (!sender.limit.take(6, 5, now))
        return false;
    if (!host && kind == SignalKind::Offer && r.end() && epoch >= typing_.epoch) {
        if (epoch != typing_.epoch) {
            for (auto& [_, state] : typing_.peers)
                state.until = {};
            sender.received = 0;
            typing_.epoch = epoch;
            typing_.sent = false;
        }
        typing_.ack = true;
        return true;
    }
    if (epoch != typing_.epoch)
        return false;
    if (host && kind == SignalKind::Ack && sender.offers && r.end()) {
        sender.ready = true;
        return true;
    }
    const Id seq = r.number();
    if (!seq || seq <= sender.received)
        return false;
    if (host && kind == SignalKind::Edit && sender.ready) {
        const auto active = r.number(1);
        if (!r.end() || active > 1)
            return false;
        // A client supplies only a bit. Author and display name come from
        // the admitted roster. No message IDs, drafts or history are involved.
        sender.received = seq;
        sender.until = active ? now + expire : Clock::time_point{};
        ++typing_.revision;
        return true;
    }
    if (host || kind != SignalKind::Snapshot || !sender.ready)
        return false;
    const auto count = r.number(1);
    if (count > MaximumMembers)
        return false;
    std::map<Id, Clock::time_point> next;
    for (Id i = 0; i < count; ++i) {
        const auto peer = r.number(), lifetime = r.number(1);
        if (!lifetime || lifetime > 40 || !eligible(peer) ||
            !next.emplace(peer, now + std::chrono::milliseconds(lifetime * 100)).second)
            return false;
    }
    if (!r.end())
        return false;
    sender.received = seq;
    for (auto& [_, state] : typing_.peers)
        state.until = {};
    for (const auto& [peer, until] : next)
        typing_.peers[peer].until = until;
    return true;
}

void Channel::poll_typing(std::vector<Packet>& packets, Clock::time_point now) {
    if (typing_.local_until != Clock::time_point{} && typing_.local_until <= now)
        clear_typist(context_.local);
    const bool active = typing_.local_until > now;
    if (context_.local != context_.host) {
        if (!typing_.epoch || !eligible(context_.host))
            return;
        if (typing_.ack) {
            packets.push_back(
                {context_.host, signal_header(SignalKind::Ack, context_.room, typing_.epoch, typing_.race)});
            typing_.ack = false;
            typing_.peers[context_.host].ready = true;
            return;
        }
        if (now < typing_.next_send ||
            (typing_.sent == active && (!active || now < typing_.peers[context_.host].next_update)))
            return;
        auto frame = signal_header(SignalKind::Edit, context_.room, typing_.epoch, typing_.race);
        put(frame, ++typing_.sequence);
        frame.push_back(active);
        packets.push_back({context_.host, std::move(frame)});
        typing_.sent = active;
        typing_.next_send = now + throttle;
        typing_.peers[context_.host].next_update = now + renew;
        return;
    }
    for (auto& [id, p] : typing_.peers)
        if (p.until != Clock::time_point{} && p.until <= now)
            clear_typist(id);
    for (const auto& peer : context_.members) {
        if (packets.size() >= 2)
            break;
        if (!eligible(peer.id))
            continue;
        auto& target = typing_.peers[peer.id];
        if (!target.ready) {
            if (target.offers < 3 && now >= target.next_offer) {
                packets.push_back(
                    {peer.id, signal_header(SignalKind::Offer, context_.room, typing_.epoch, typing_.race)});
                ++target.offers;
                target.next_offer = now + 2s;
            }
            continue;
        }
        if (now < target.next_send || (target.published == typing_.revision &&
                                       (target.next_update == Clock::time_point{} || now < target.next_update)))
            continue;
        auto frame = signal_header(SignalKind::Snapshot, context_.room, typing_.epoch, typing_.race);
        put(frame, ++typing_.sequence);
        const auto at = frame.size();
        frame.push_back(0);
        const auto add = [&](Id id, Clock::time_point until) {
            if (until <= now || id == peer.id)
                return;
            ++frame[at];
            put(frame, id);
            const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(until - now).count();
            frame.push_back(static_cast<std::uint8_t>((ms + 99) / 100));
        };
        add(context_.local, typing_.local_until);
        for (const auto& [id, p] : typing_.peers)
            add(id, p.until);
        target.next_update = frame[at] ? now + renew : Clock::time_point{};
        target.published = typing_.revision;
        target.next_send = now + throttle;
        packets.push_back({peer.id, std::move(frame)});
    }
}
