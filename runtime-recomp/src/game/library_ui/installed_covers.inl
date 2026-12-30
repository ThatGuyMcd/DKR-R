// A receipt is the link between a local asset and its catalogue listing.
// Never match by a display name. Keep locally supplied portraits for imports
// and for any ambiguous, unavailable or unlinked listing.
struct InstalledCovers {
    std::shared_ptr<const StoreJson> catalogue;
    std::shared_ptr<const dkr::store::InstallView> installations;
    std::map<std::string, const StoreJson*> by_member;
    std::uint64_t revision = 0;
};

const InstalledCovers& CurrentInstalledCovers() {
    static InstalledCovers cache;
    const auto store = dkr::store::service().view();
    const auto receipts = dkr::store::installations().view();
    if (cache.catalogue == store->items && cache.installations == receipts)
        return cache;
    cache.catalogue = store->items;
    cache.installations = receipts;
    cache.by_member.clear();
    ++cache.revision;
    if (!cache.catalogue || !cache.catalogue->is_array() || !receipts)
        return cache;
    std::map<std::string, const StoreJson*> listings;
    for (const auto& row : *cache.catalogue) {
        if (!row.is_object() || (StoreText(row, "image", 2048).empty() && StoreText(row, "imageUrl", 2048).empty()))
            continue;
        const auto id = StoreText(row, "id", 160);
        if (!id.empty())
            listings.emplace(id, &row);
    }
    for (const auto& receipt : receipts->records) {
        if (StoreText(receipt, "state", 80) != "Installed")
            continue;
        const auto listing = listings.find(StoreText(receipt, "item", 160));
        const auto members = receipt.find("members");
        if (listing == listings.end() || members == receipt.end() || !members->is_array())
            continue;
        for (const auto& member : *members) {
            const auto key = StoreText(member, "key", 512);
            if (key.empty())
                continue;
            auto [it, inserted] = cache.by_member.emplace(key, listing->second);
            if (!inserted && it->second != listing->second)
                it->second = nullptr;
        }
    }
    return cache;
}

std::uint64_t InstalledCoverRevision() {
    return CurrentInstalledCovers().revision;
}

void UseInstalledCover(LibraryCardView& view, const std::string& member) {
    const auto& cache = CurrentInstalledCovers();
    const auto found = cache.by_member.find(member);
    if (found == cache.by_member.end() || !found->second)
        return;
    // Aliasing keeps the immutable snapshot alive until this card is rebuilt.
    auto row = std::shared_ptr<const StoreJson>(cache.catalogue, found->second);
    view.preview_height = 112.F;
    view.preview = [row](float w, float h) { StoreCover(*row, w, h); };
}
