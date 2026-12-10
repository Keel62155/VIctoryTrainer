// SPDX-License-Identifier: GPL-3.0-or-later
    std::vector<std::string> favoriteIds_,recentIds_;
    shvi::ui::Page* favoritesPage_=nullptr;
    bool favoritesDirty_=false;
    void NoteRecent(const std::string& id) {
        std::erase(recentIds_,id);recentIds_.insert(recentIds_.begin(),id);
        if(recentIds_.size()>24)recentIds_.resize(24);favoritesDirty_=true;
    }
    void BuildFavorites(shvi::ui::Menu& menu) {
        if(!favoritesPage_)return;auto& p=*favoritesPage_;p.ClearItems();
        p.Section("FAVORITES - F7 toggles the highlighted feature");
        for(const auto& id:favoriteIds_)if(auto* f=Find(id))AddFeatureRow(p,*f,menu,true);
        if(favoriteIds_.empty())p.Section("Highlight any feature and press F7");
        p.Section("RECENTLY USED");
        for(const auto& id:recentIds_)if(auto* f=Find(id))AddFeatureRow(p,*f,menu,true);
    }
    void SaveFavorites() {
        if(!favoritesDirty_||storageDir_.empty())return;
        std::string text;
        for(const auto& id:favoriteIds_)text+="f "+id+"\n";
        for(const auto& id:recentIds_)text+="r "+id+"\n";
        if(WriteText(storageDir_+"trainer_favorites.txt",text))favoritesDirty_=false;
    }
    void LoadFavorites(const std::string& text) {
        std::istringstream input(text);std::string kind,id;
        while(input>>kind>>id) {
            if(id.size()>96||!Find(id))continue;
            auto* list=kind=="f"?&favoriteIds_:kind=="r"?&recentIds_:nullptr;
            if(list&&list->size()<(kind=="f"?64u:24u)&&std::find(list->begin(),list->end(),id)==list->end())list->push_back(id);
        }
    }
public:
    bool IsFavorite(const std::string& id) const {return std::find(favoriteIds_.begin(),favoriteIds_.end(),id)!=favoriteIds_.end();}
    bool ToggleFavorite(const std::string& id) {
        if(!Find(id))return false;
        if(IsFavorite(id))std::erase(favoriteIds_,id);
        else {if(favoriteIds_.size()>=64)return false;favoriteIds_.push_back(id);}
        favoritesDirty_=true;SaveFavorites();return true;
    }
private:
