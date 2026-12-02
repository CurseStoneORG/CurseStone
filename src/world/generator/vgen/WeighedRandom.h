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

#pragma once
#include "cursestone/CsExport.h"

#include "vgen/Random.h"

namespace vgen {

class CS_API WeighedRandom {
public:

	class WeighedRandomItem {
	public:
		WeighedRandomItem()
			:   mRandomWeight(-128){
		}

		WeighedRandomItem(int randomWeight)
			:   mRandomWeight(randomWeight){
		}

		bool isValid() const {
			return mRandomWeight >= 0;
		}

		int getWeight() const {
			return mRandomWeight;
		}
	private:
		int mRandomWeight;
	};

	template<typename T>
	static int getTotalWeight(const T& items) {
		int totalWeight = 0;

		for (typename T::const_iterator it = items.begin(); it != items.end(); ++it) {
			totalWeight += it->getWeight();
		}

		return totalWeight;
	}

	template<typename T>
	static const T* getRandomItem(Random* random, const std::vector<T>& items, int totalWeight) {
		if (items.empty()) {
			return nullptr;
		}

		int selection = random->nextInt(totalWeight);

		for (typename std::vector<T>::const_iterator it = items.begin(); it != items.end(); ++it) {
			selection -= it->getWeight();
			if (selection < 0) {
				return &(*it);
			}
		}
		return nullptr;
	}

	template<typename T>
	static T* getRandomItem(Random* random, std::vector<T>& items, int totalWeight) {
		if (items.empty()) {
			return nullptr;
		}

		int selection = random->nextInt(totalWeight);

		for (typename std::vector<T>::iterator it = items.begin(); it != items.end(); ++it) {
			selection -= it->getWeight();
			if (selection < 0) {
				return &(*it);
			}
		}
		return nullptr;
	}

	template<typename T>
	static const T* getRandomItem(Random* random, const std::vector<T>& items) {
		return getRandomItem(random, items, getTotalWeight(items));
	}

	template<typename T>
	static T* getRandomItem(Random* random, std::vector<T>& items) {
		return getRandomItem(random, items, getTotalWeight(items));
	}

	template<typename T>
	static int getRandomItemIndex(Random* random, const T& items, int totalWeight) {
		int selection = random->nextInt(totalWeight);

		for (unsigned int i = 0; i < items.size(); ++i) {
			selection -= items[i].getWeight();
			if (selection < 0) {
				return i;
			}
		}
		return -1;
	}

	template<typename T>
	static int getRandomItemIndex(Random* random, const T& items) {
		return getRandomItemIndex(random, items, getTotalWeight(items));
	}

//     static int getTotalWeight(WeighedRandomItem items) {
//         int totalWeight = 0;
//
//         for (unsigned int i = 0; i < items.size(); ++i) {
//             WeighedRandomItem& item = items[i];
//             totalWeight += item.randomWeight;
//         }
//         return totalWeight;
//     }

//     static WeighedRandomItem getRandomItem(Random* random, WeighedRandomItem[] items, int totalWeight) {
//
//         if (totalWeight <= 0) {
//             throw /*new*/ IllegalArgumentException();
//         }
//
//         int selection = random->nextInt(totalWeight);
//         for (unsigned int i = 0; i < items.size(); ++i) {
//             WeighedRandomItem& item = items[i];
//         //for (auto&& item : items) {
//             selection -= item.randomWeight;
//             if (selection < 0) {
//                 return item;
//             }
//         }
//         return nullptr;
//     }

//     static WeighedRandomItem getRandomItem(Random* random, WeighedRandomItem[] items) {
//         return getRandomItem(random, items, getTotalWeight(items));
//     }
};

} // namespace vgen

