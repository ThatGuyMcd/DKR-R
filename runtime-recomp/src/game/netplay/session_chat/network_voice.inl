// Called only by the authenticated owner with the party lock held. Never wait
// for audio work and never let a full voice queue block a race packet.
{
    namespace voice = dkr::voice;
    const auto now = voice::Clock::now();
    std::array<voice::Id, voice::Seats> drivers{};
    if (party.enabled && !party.stopping && roster.connected) {
        const auto& seats = party.party.snapshot();
        for (unsigned i = 0; i < drivers.size(); ++i) {
            const auto* racer = party.party.find(seats.controls[i].member);
            if (racer && racer->connected && racer->role == watch::Role::Racer && racer->port == i)
                drivers[i] = racer->id;
        }
    }
    voice::room.configure(party.enabled && roster.connected ? match_id_ : 0, sender_id_,
                          is_host_ ? sender_id_ : host_sender_id_, drivers, party.running && !party.stopping);
    std::array<voice::Id, 16> destinations{};
    if (party.enabled && !party.stopping && roster.connected) {
        if (is_host_) {
            unsigned n = 0;
            for (const auto& peer : party.peers)
                if (peer.id && n < destinations.size())
                    destinations[n++] = peer.id;
        } else
            destinations[0] = host_sender_id_;
    }
    dkr::faces::room.configure(party.enabled && roster.connected ? match_id_ : 0, sender_id_,
                               is_host_ ? sender_id_ : host_sender_id_, drivers, destinations);
    if (party.enabled && !party.stopping && party.outgoing_bytes < 1024 &&
        transport_->buffered_bytes(TransportTrafficClass::Realtime) < 1024) {
        auto picture = dkr::faces::room.poll(now);
        if (picture.target && (!is_host_ || party.peer(picture.target)))
            (void)party.enqueue({picture.target, watch::LinkKind::Extension, TransportTrafficClass::Realtime,
                                 std::move(picture.message)});
    }
    for (auto& packet : voice::room.poll(now)) {
        if (party.outgoing_bytes > 4096 || transport_->buffered_bytes(TransportTrafficClass::Realtime) > 4096)
            break;
        if ((is_host_ && !party.peer(packet.to)) || (!is_host_ && packet.to != host_sender_id_))
            continue;
        (void)party.enqueue(
            {packet.to, watch::LinkKind::Extension, TransportTrafficClass::Realtime, std::move(packet.data)});
    }
}
