// parking_sim_ascii.cpp
// C++17 single-file ASCII parking lot simulation (expert OOP + simulation CLI).
// Compile: g++ -std=c++17 -O2 -o parking_sim_ascii parking_sim_ascii.cpp

#include <iostream>
#include <vector>
#include <memory>
#include <string>
#include <optional>
#include <limits>
#include <algorithm>
#include <random>
#include <map>
#include <chrono>
#include <iomanip>

using namespace std;
using ms = chrono::milliseconds;

// -----------------------------
// Utility: Random
// -----------------------------
static std::mt19937_64 rng((unsigned)chrono::high_resolution_clock::now().time_since_epoch().count());

int randint(int a, int b) {
	std::uniform_int_distribution<int> dist(a, b);
	return dist(rng);
}

// -----------------------------
// Vehicle Hierarchy
// -----------------------------
struct VehicleBase {
	virtual string typeName() const = 0;
	virtual bool requiresElectricity() const { return false; }
	virtual bool requiresHandicappedAccess() const { return false; }
	virtual bool isVIP() const { return false; }
	virtual ~VehicleBase() = default;
};

struct Car : public VehicleBase {
	string typeName() const override { return "Car"; }
};

struct ElectricCar : public VehicleBase {
	string typeName() const override { return "ElectricCar"; }
	bool requiresElectricity() const override { return true; }
};

struct HandicappedCar : public VehicleBase {
	string typeName() const override { return "HandicappedCar"; }
	bool requiresHandicappedAccess() const override { return true; }
};

struct VIPCar : public VehicleBase {
	string typeName() const override { return "VIPCar"; }
	bool isVIP() const override { return true; }
};

// Factory helper
unique_ptr<VehicleBase> randomVehicle() {
	int r = randint(1, 100);
	if (r <= 40) return make_unique<Car>();
	if (r <= 60) return make_unique<ElectricCar>();
	if (r <= 80) return make_unique<HandicappedCar>();
	return make_unique<VIPCar>(); // ~20% VIP
}

// -----------------------------
// Access Policies
// -----------------------------
struct AccessPolicy {
	virtual bool canAccess(const VehicleBase&) const = 0;
	virtual string name() const = 0;
	virtual ~AccessPolicy() = default;
};

struct StandardAccessPolicy : public AccessPolicy {
	bool canAccess(const VehicleBase&) const override { return true; }
	string name() const override { return "STANDARD"; }
};

struct EVAccessPolicy : public AccessPolicy {
	bool canAccess(const VehicleBase& v) const override { return v.requiresElectricity(); }
	string name() const override { return "EV_ONLY"; }
};

struct HandicappedAccessPolicy : public AccessPolicy {
	bool canAccess(const VehicleBase& v) const override { return v.requiresHandicappedAccess(); }
	string name() const override { return "HANDICAPPED_ONLY"; }
};

struct VIPAccessPolicy : public AccessPolicy {
	bool canAccess(const VehicleBase& v) const override { return v.isVIP(); }
	string name() const override { return "VIP_ONLY"; }
};

// -----------------------------
// Weight Strategies
// -----------------------------
struct WeightStrategy {
	virtual double compute(int floor, int row, int pos) const = 0;
	virtual string name() const = 0;
	virtual ~WeightStrategy() = default;
};

struct BaseWeightStrategy : public WeightStrategy {
	double compute(int floor, int row, int pos) const override {
		return floor * 1.5 + row * 1.2 + pos * 1.0;
	}
	string name() const override { return "BASE"; }
};

struct VIPWeightStrategy : public WeightStrategy {
	double compute(int floor, int row, int pos) const override {
		// VIP prefers nearest/lowest floor with small penalty
		return floor * 0.4 + row * 0.3 + pos * 0.2;
	}
	string name() const override { return "VIP"; }
};

struct EVWeightStrategy : public WeightStrategy {
	double compute(int floor, int row, int pos) const override {
		return floor * 1.0 + row * 0.8 + pos * 0.6;
	}
	string name() const override { return "EV"; }
};

struct HandicappedWeightStrategy : public WeightStrategy {
	double compute(int, int, int) const override {
		return 0.5; // top priority
	}
	string name() const override { return "HANDICAPPED"; }
};

// -----------------------------
// ParkingSlot
// -----------------------------
enum class SlotKind { STANDARD, VIP, EV, HANDICAPPED };

struct ParkingSlot {
	int floor;
	int row;
	int pos;
	SlotKind kind;
	bool available;
	unique_ptr<AccessPolicy> accessPolicy;
	unique_ptr<WeightStrategy> weightStrategy;
	optional<string> occupantType; // store typeName when occupied

	ParkingSlot(int f, int r, int p, SlotKind k,
		unique_ptr<AccessPolicy> policy,
		unique_ptr<WeightStrategy> strategy,
		bool avail = true)
		: floor(f), row(r), pos(p), kind(k), available(avail),
		accessPolicy(move(policy)), weightStrategy(move(strategy)), occupantType(nullopt) {
	}

	bool canBeUsedBy(const VehicleBase& v) const {
		return available && accessPolicy->canAccess(v);
	}
	double score() const {
		return weightStrategy->compute(floor, row, pos);
	}
	string kindLabel() const {
		switch (kind) {
		case SlotKind::STANDARD: return "S";
		case SlotKind::VIP: return "V";
		case SlotKind::EV: return "E";
		case SlotKind::HANDICAPPED: return "H";
		}
		return "?";
	}
	string displayChar() const {
		if (!available) return "X"; // occupied
		return kindLabel();
	}
	void occupy(const VehicleBase& v) {
		available = false;
		occupantType = v.typeName();
	}
	void freeSlot() {
		available = true;
		occupantType = nullopt;
	}
};

// -----------------------------
// ParkingManager: manages slots and occupancy
// -----------------------------
struct ParkingManager {
private:
	vector<unique_ptr<ParkingSlot>> slots;
public:
	void addSlot(unique_ptr<ParkingSlot> s) {
		slots.push_back(move(s));
	}

	// Find best slot for a vehicle and park it (if possible).
	// Returns pointer to slot if parked, or nullptr if no slot.
	ParkingSlot* parkVehicle(const VehicleBase& v) {
		ParkingSlot* best = nullptr;
		double bestScore = numeric_limits<double>::infinity();

		for (auto& sPtr : slots) {
			ParkingSlot* s = sPtr.get();
			if (s->canBeUsedBy(v)) {
				double sc = s->score();
				if (sc < bestScore) {
					bestScore = sc;
					best = s;
				}
			}
		}
		if (best) {
			best->occupy(v);
			return best;
		}
		return nullptr;
	}

	// Free a specific slot by coordinates (floor,row,pos)
	bool freeSlot(int floor, int row, int pos) {
		for (auto& s : slots) {
			if (s->floor == floor && s->row == row && s->pos == pos) {
				if (!s->available) { s->freeSlot(); return true; }
				return false;
			}
		}
		return false;
	}

	// Random departure: choose an occupied slot and free it
	optional<pair<int, int>> randomDeparture() {
		vector<ParkingSlot*> occupied;
		for (auto& sPtr : slots) if (!sPtr->available) occupied.push_back(sPtr.get());
		if (occupied.empty()) return nullopt;
		int idx = randint(0, (int)occupied.size() - 1);
		ParkingSlot* chosen = occupied[idx];
		chosen->freeSlot();
		return make_pair(chosen->floor, chosen->row);
	}

	// Return pointer to slot by coords
	ParkingSlot* findSlot(int floor, int row, int pos) {
		for (auto& s : slots) if (s->floor == floor && s->row == row && s->pos == pos) return s.get();
		return nullptr;
	}

	// Display ASCII layout: grouped by floor -> rows -> positions
	void displayAscii() const {
		// gather structure: find max floors, rows, positions
		int maxF = 0, maxR = 0, maxP = 0;
		for (auto& s : slots) {
			maxF = max(maxF, s->floor);
			maxR = max(maxR, s->row);
			maxP = max(maxP, s->pos);
		}
		for (int f = 1; f <= maxF; ++f) {
			cout << "\n=== FLOOR " << f << " ===\n";
			for (int r = 1; r <= maxR; ++r) {
				cout << "Row " << setw(2) << r << " : ";
				for (int p = 1; p <= maxP; ++p) {
					// find slot
					const ParkingSlot* sfound = nullptr;
					for (auto& s : slots) if (s->floor == f && s->row == r && s->pos == p) { sfound = s.get(); break; }
					if (!sfound) {
						cout << "[ ] ";
					}
					else {
						string ch = sfound->displayChar();
						if (!sfound->available) {
							// occupied -> show lowercase kind e.g. 's' or X
							if (ch == "X") cout << "[X] ";
							else cout << "[" << tolower(ch[0]) << "] ";
						}
						else {
							cout << "[" << ch << "] ";
						}
					}
				}
				cout << '\n';
			}
		}

		cout << "\nLegend: [S]=Standard [V]=VIP [E]=EV [H]=Handicapped [X]=Occupied\n";
		cout << "Lowercase letter (e.g. [s]) means occupied but kept type marker; [X] is generic occupied.\n";
	}

	// Statistics
	struct Stats {
		int total = 0;
		int available = 0;
		map<string, int> byTypeTotal;
		map<string, int> byTypeAvailable;
	};

	Stats gatherStats() const {
		Stats st;
		for (auto& s : slots) {
			st.total++;
			string t;
			switch (s->kind) {
			case SlotKind::STANDARD: t = "STANDARD"; break;
			case SlotKind::VIP: t = "VIP"; break;
			case SlotKind::EV: t = "EV"; break;
			case SlotKind::HANDICAPPED: t = "HANDICAPPED"; break;
			}
			st.byTypeTotal[t]++;
			if (s->available) { st.available++; st.byTypeAvailable[t]++; }
		}
		return st;
	}

	// For simulation step: try to park a vehicle (returns pointer) without logging
	ParkingSlot* tryParkVehicle(unique_ptr<VehicleBase> v) {
		return parkVehicle(*v);
	}
};

// -----------------------------
// Convenience: build a sample lot
// -----------------------------
unique_ptr<ParkingManager> buildSampleParking() {
	auto pm = make_unique<ParkingManager>();

	// Layout: 3 floors, 3 rows, 5 positions each (example)
	int floors = 3, rows = 3, positions = 5;

	for (int f = 1; f <= floors; ++f) {
		for (int r = 1; r <= rows; ++r) {
			for (int p = 1; p <= positions; ++p) {
				// Decide slot kind by some pattern for variety
				SlotKind k;
				if (p == 1 && r == 1) k = SlotKind::HANDICAPPED;
				else if ((r == 1 && p == 2) || (f == 1 && p == 3)) k = SlotKind::VIP;
				else if ((p % 4) == 0) k = SlotKind::EV;
				else k = SlotKind::STANDARD;

				// Policies & strategies
				unique_ptr<AccessPolicy> policy;
				unique_ptr<WeightStrategy> strategy;
				switch (k) {
				case SlotKind::STANDARD:
					policy = make_unique<StandardAccessPolicy>();
					strategy = make_unique<BaseWeightStrategy>();
					break;
				case SlotKind::VIP:
					policy = make_unique<VIPAccessPolicy>();
					strategy = make_unique<VIPWeightStrategy>();
					break;
				case SlotKind::EV:
					policy = make_unique<EVAccessPolicy>();
					strategy = make_unique<EVWeightStrategy>();
					break;
				case SlotKind::HANDICAPPED:
					policy = make_unique<HandicappedAccessPolicy>();
					strategy = make_unique<HandicappedWeightStrategy>();
					break;
				}

				// Randomize initial occupancy lightly
				bool available = (randint(1, 100) > 30); // 70% available
				// Make sure handicapped and EV mostly available
				if (k == SlotKind::HANDICAPPED) available = (randint(1, 100) > 10);
				if (k == SlotKind::EV) available = (randint(1, 100) > 20);

				pm->addSlot(make_unique<ParkingSlot>(f, r, p, k, move(policy), move(strategy), available));
			}
		}
	}

	return pm;
}

// -----------------------------
// CLI / Simulation loop
// -----------------------------
void showMenu() {
	cout << "\n=== ASCII Parking Simulator ===\n"
		<< "1) Show parking layout\n"
		<< "2) Spawn random vehicle and auto-park\n"
		<< "3) Manually park a vehicle (choose type)\n"
		<< "4) Remove a vehicle by coordinates\n"
		<< "5) Random departure (one car leaves)\n"
		<< "6) Step simulation (N arrivals + random departures)\n"
		<< "7) Show statistics\n"
		<< "8) Reset lot\n"
		<< "9) Quit\n"
		<< "Choose an option: ";
}

unique_ptr<VehicleBase> createVehicleByChoice(int choice) {
	switch (choice) {
	case 1: return make_unique<Car>();
	case 2: return make_unique<ElectricCar>();
	case 3: return make_unique<HandicappedCar>();
	case 4: return make_unique<VIPCar>();
	default: return nullptr;
	}
}

void showVehicleMenu() {
	cout << "Choose vehicle type:\n"
		<< "1) Car\n"
		<< "2) Electric Car\n"
		<< "3) Handicapped Car\n"
		<< "4) VIP Car\n"
		<< "Choice: ";
}

int main() {
	ios::sync_with_stdio(false);
	cin.tie(nullptr);

	cout << "ASCII Parking Lot Simulation — Expert OOP Model\n";

	auto manager = buildSampleParking();

	bool running = true;
	while (running) {
		showMenu();
		int opt;
		if (!(cin >> opt)) { cin.clear(); string dummy; getline(cin, dummy); continue; }

		switch (opt) {
		case 1: { // show layout
			manager->displayAscii();
			break;
		}
		case 2: { // spawn random vehicle and auto-park
			auto v = randomVehicle();
			cout << "Spawned vehicle: " << v->typeName() << "\n";
			auto parked = manager->parkVehicle(*v);
			if (parked) {
				cout << "Parked at Floor " << parked->floor << " Row " << parked->row << " Pos " << parked->pos << "\n";
			}
			else {
				cout << "No suitable slot found for " << v->typeName() << "\n";
			}
			break;
		}
		case 3: { // manual vehicle creation then park
			showVehicleMenu(); int vc; if (!(cin >> vc)) { cin.clear(); string d; getline(cin, d); break; }
			auto v = createVehicleByChoice(vc);
			if (!v) { cout << "Invalid choice.\n"; break; }
			cout << "Created vehicle: " << v->typeName() << "\n";
			auto parked = manager->parkVehicle(*v);
			if (parked) cout << "Parked at Floor " << parked->floor << " Row " << parked->row << " Pos " << parked->pos << "\n";
			else cout << "No suitable slot available for " << v->typeName() << "\n";
			break;
		}
		case 4: { // remove by coords
			int f, r, p; cout << "Enter floor row pos (space separated): "; if (!(cin >> f >> r >> p)) { cin.clear(); string d; getline(cin, d); break; }
			auto s = manager->findSlot(f, r, p);
			if (!s) { cout << "No such slot.\n"; break; }
			if (s->available) cout << "Slot already available.\n";
			else { manager->freeSlot(f, r, p); cout << "Freed slot " << f << "/" << r << "/" << p << "\n"; }
			break;
		}
		case 5: { // random departure
			auto res = manager->randomDeparture();
			if (res) cout << "Random departure freed a vehicle from Floor " << res->first << " Row " << res->second << "\n";
			else cout << "No occupied slots to free.\n";
			break;
		}
		case 6: { // step simulation
			int arrivals, departures; cout << "Number of arrivals to spawn: "; if (!(cin >> arrivals)) { cin.clear(); string d; getline(cin, d); break; }
			cout << "Number of random departures: "; if (!(cin >> departures)) { cin.clear(); string d; getline(cin, d); break; }
			for (int i = 0;i < arrivals;i++) {
				auto v = randomVehicle();
				auto parked = manager->parkVehicle(*v);
				if (parked) {
					cout << "Arrival parked: " << v->typeName() << " -> F" << parked->floor << "R" << parked->row << "P" << parked->pos << "\n";
				}
				else {
					cout << "Arrival could not park: " << v->typeName() << "\n";
				}
			}
			for (int i = 0;i < departures;i++) {
				auto res = manager->randomDeparture();
				if (res) cout << "Departure from F" << res->first << " R" << res->second << "\n";
				else cout << "No more occupied to depart.\n";
			}
			break;
		}
		case 7: { // stats
			auto st = manager->gatherStats();
			cout << "\n--- Parking Statistics ---\n";
			cout << "Total slots: " << st.total << "\n";
			cout << "Available slots: " << st.available << "\n";
			cout << "Occupied slots: " << (st.total - st.available) << "\n\n";
			cout << left << setw(15) << "Type" << setw(10) << "Total" << setw(12) << "Available" << "\n";
			for (auto &kv : st.byTypeTotal) {
				string t = kv.first;
				int tot = kv.second;
				int av = st.byTypeAvailable.count(t) ? st.byTypeAvailable.at(t) : 0;
				cout << left << setw(15) << t << setw(10) << tot << setw(12) << av << "\n";
			}
			break;
		}
		case 8: { // reset
			cout << "Reset parking lot to new random sample? (y/n) ";
			char c; cin >> c;
			if (c == 'y' || c == 'Y') manager = buildSampleParking();
			break;
		}
		case 9: {
			running = false; cout << "Exiting simulation.\n"; break;
		}
		default:
			cout << "Unknown option.\n";
		} // switch
	} // while

	return 0;
}
