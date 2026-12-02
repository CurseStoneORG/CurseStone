/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| |   | | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
| \__/\ |_| | |  \__ \  __/\__/ / || (_) | | | |  __/
 \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___|

 * CurseStone | Open Source Server Software
 *
 * Copyright (C) 2026 CurseStoneORG
 *
 * Developed by CurseStoneORG.
 * Built for an open and extensible Minecraft server ecosystem.
 *
 * Licensed under the GNU Lesser General Public License v3.0 or later.
 * You may study, modify, and redistribute this software under its license.
 *
 * License: https://www.gnu.org/licenses/lgpl-3.0.html
 * Repository: https://github.com/CurseStoneORG/CurseStone
 *
 */
// Location — Position + yaw + pitch. Mirrors level/Location.
#pragma once
#include "cursestone/CsExport.h"
#include "Position.h"

namespace cursestone::world {

class CS_API Location : public Position {
  public:
    Location() = default;
    Location(double x, double y, double z, std::shared_ptr<World> l = nullptr, double yaw = 0.0,
             double pitch = 0.0)
        : Position(x, y, z, std::move(l)), yaw_(yaw), pitch_(pitch) {
    }

    double yaw() const {
        return yaw_;
    }
    double pitch() const {
        return pitch_;
    }
    void setYaw(double y) {
        yaw_ = y;
    }
    void setPitch(double p) {
        pitch_ = p;
    }

  protected:
    double yaw_{0}, pitch_{0};
};

} // namespace cursestone::world
