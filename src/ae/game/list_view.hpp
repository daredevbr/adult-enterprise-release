#pragma once
#include "ae/core/playlist.hpp"
#include <memory>

namespace ae::game::lists {
enum class Op { slot, add, play, stop, save, move, cycles, remove };
struct Command {
    Op op{};
    int row{},delta{};
};
struct Line {
    std::string label;
    size_t stages{};
    unsigned cycles{};
    bool available{};
};
struct Sheet {
    size_t slot{},item{},stage{};
    bool playing{},paused{},dirty{},writable{},canAdd{};
    std::vector<Line> lines;
};
using Snapshot=std::shared_ptr<const Sheet>;
enum class Notice { none, added, invalid, saved, refused, stopped, complete, full };

inline const char* message(Notice n,bool pt) {
    switch (n) {
    case Notice::added: return pt?"Adicionada à lista.":"Added to playlist.";
    case Notice::invalid: return pt?"Confira os pacotes, as etapas, o apoio e os papéis.":"Check packs, stages, support and roles.";
    case Notice::saved: return pt?"Listas salvas.":"Playlists saved.";
    case Notice::refused: return pt?"Não foi possível salvar as listas.":"Unable to save playlists.";
    case Notice::stopped: return pt?"Lista interrompida.":"Playlist stopped.";
    case Notice::complete: return pt?"Lista concluída. Cena disponível.":"Playlist complete. Scene still active.";
    case Notice::full: return pt?"Lista cheia. Selecione outra lista.":"Playlist full. Choose another playlist.";
    default: return "";
    }
}
}
