#include "RobotBase.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <cstdlib>
#include <ctime>
#include <cmath>
#include <algorithm>
#include <thread>
#include <chrono>
#include <dlfcn.h>     // dlopen, dlsym
#include <filesystem>


struct Config {
    int height = 20;
    int width = 20;
    int max_rounds = 200;
    double sleep_interval = 0.5;
    bool live = true;
    int Flamethrowers = 5; // # of traps to place
    int pits = 5;
    int mounds = 5;
};

Config load_config(const std::string& filename) {
    Config cfg;                      // starts with the defaults
    std::ifstream file(filename);
    // TODO A: if the file didn't open, print an error and return cfg // DONE WITH AI

    if (!file.is_open()) {
        std::cerr << "Error: Could not open config file: " << filename << std::endl;
        return cfg;
    }

    std::string line;
    while (std::getline(file, line)) {
        size_t colon = line.find(':');
        // TODO B: if colon == std::string::npos, skip this line (continue) // DONE WITH AI
        if (colon == std::string::npos) {
            continue;
        }

        std::string key   = line.substr(0, colon);
        std::string value = line.substr(colon + 1);

        if (key == "Arena_Size") {
            std::istringstream ss(value);
            ss >> cfg.height >> cfg.width;
        }
        else if (key == "Max_Rounds") {
            cfg.max_rounds = std::stoi(value);
        }

        // TODO C: add the other 5 keys the same way
        //   Sleep_interval uses std::stod (for doubles)
        //   Game_State_Live: cfg.live = (value == "true"); // DONE WITH AI

        else if (key == "Sleep_interval") {
            cfg.sleep_interval = std::stod(value);
        }
        else if (key == "Flamethrowers") {
            cfg.Flamethrowers = std::stoi(value);
        }
        else if (key == "Pits") {
            cfg.pits = std::stoi(value);
        }
        else if (key == "Mounds") {
            cfg.mounds = std::stoi(value);
        }
        else if (key == "Game_State_Live") {
            cfg.live = (value == "true");
        }
    }
    return cfg;
};





class Arena {

public:
    std::vector<char> m_board;
    std::vector<char> m_terrain;
    std::vector<void*> m_handles;
    std::vector<RobotBase*> m_robots;
    Config m_cfg;


    Arena(const Config& cfg) : m_cfg(cfg) { // builds board with cfg width*height and fills with .
        m_board = std::vector<char>(m_cfg.width * m_cfg.height, '.'); 
        m_terrain = std::vector<char>(m_cfg.width * m_cfg.height, '.');
    }

    ~Arena() {
        for (RobotBase* robot : m_robots) {
            delete robot;}
        for (void* handle : m_handles) {
            dlclose(handle);}
    }

    char get_cell(int row, int col) { // retruns index
        int index = row * m_cfg.width + col;
        return m_board[index];
    }
    void set_cell(int row, int col, char c) {
        int index = row * m_cfg.width + col;
        m_board[index] = c;
    }

    // returns the robot standing at (row, col), or nullptr if none
    RobotBase* robot_at(int row, int col) {
        for (RobotBase* robot : m_robots) {
            int r, c;
            robot->get_current_location(r, c);
            if(r == row && c == col) {
                return robot;
            }
        }
        return nullptr;
    }

    void print_board() {
        for (int row = 0; row < m_cfg.height; ++row) {
            for (int col = 0; col < m_cfg.width; ++col) {
                char cell = get_cell(row, col);

                if (cell == 'R' || cell == 'X') {
                    RobotBase* robot = robot_at(row, col);
                    if (robot != nullptr) { // in case a robot is thought to be here but is not (out of sync)
                        std::cout << cell << robot->m_character << " "; //if it's a robot print R and whatever symbol it is
                    } else {
                        std::cout << cell << "? ";   // board says robot, but none is there: a bug to find
                    }
                }
                else {
                    std::cout << cell << "  "; // not a robot: print the obstacle or '.'
                }
            }
            std::cout << "\n";
        }
    }


    void find_empty_cell (int& row, int& col) {
        while(true) {
            row = rand() % m_cfg.height;
            col = rand() % m_cfg.width;
            if(get_cell(row, col) == '.') {
                return;}}
    }
    void place_one(char c) {
        int row, col;
        find_empty_cell(row, col);
        set_cell(row, col, c);
        m_terrain[row * m_cfg.width + col] = c;
    }
    void place_traps() {
        for(int i = 0; i < m_cfg.Flamethrowers; ++i) {
            place_one('F');}
        for(int i = 0; i < m_cfg.pits; ++i) {
            place_one('P');}
        for(int i = 0; i < m_cfg.mounds; ++i) {
            place_one('M');}
    }


    // Finding the robots in robots folder
    std::vector<std::string> find_robot_files() {
        std::vector<std::string> files;
        for(const auto& entry : std::filesystem::directory_iterator("robots")) { // for every file in my robots folder
            std::string name = entry.path().filename().string(); // entry.path() is the full path, like robots/Robot_Ratboy.cpp. .filename() keeps just Robot_Ratboy.cpp. .string() turns it into a normal std::string
            if(name.starts_with("Robot_") && name.ends_with(".cpp")) {
                std::string base = name.substr(0, name.find(".cpp"));   // "Robot_Ratboy"
                files.push_back(base);} // only returns filename (not path or file type)
        }
        return files;
    }

    // compile the .cpp into a .so; on failure skip to the next file
    void load_robots() {
        std::vector<std::string> files = find_robot_files();

        for (const std::string& base : files) {
            // make the .cpp and .so file for our robot
            std::string cpp_path = "robots/" + base + ".cpp";       // robots/Robot_Ratboy.cpp
            std::string so_path  = "./robots/lib" + base + ".so";   // ./robots/libRobot_Ratboy.so

            // load the files by running terminal commands, if failed send error and hop to next file
            std::string cmd = "g++ -shared -fPIC -o " + so_path + " " + cpp_path + " RobotBase.o -I. -std=c++20";
            std::cout << "Compiling " << cpp_path << "...\n";
            if (std::system(cmd.c_str()) != 0) {
                std::cerr << "Failed to compile " << cpp_path << "\n";
                continue;}

            // Opens the .so file and loads its code into your running program
            void* handle = dlopen(so_path.c_str(), RTLD_LAZY);
            if(handle==nullptr) {
                std::cerr << dlerror() << "\n";
                continue;}

            // Searches inside the loaded library for a function named "create_robot"
            RobotFactory create_robot = (RobotFactory)dlsym(handle, "create_robot");
            if(create_robot == nullptr) {
                std::cerr << "Failed to find 'create_robot' function, unable to create robot from .so file." << "\n";
                dlclose(handle);
                continue;}

            // Calls the function from the robot's own file, and hands you back a pointer to it
            RobotBase* robot = create_robot();
            if (robot == nullptr) {
                continue;}

            //Give it a first name and then pick a symbol for the robot
            robot->m_name = base.substr(6); //skips Robot_
            std::string symbols = "@#$%&!*+=~";
            robot->m_character = symbols[m_robots.size() % symbols.size()];

            // setting board size
            robot->set_boundaries(m_cfg.height, m_cfg.width);

            //Placing robot with it's name
            int row, col;
            find_empty_cell(row, col);
            set_cell(row, col, 'R');
            robot->move_to(row, col);

            m_robots.push_back(robot);  
            m_handles.push_back(handle);
        }
    }


    int count_alive() { // how many robots still have health > 0
        int alive = 0;
        for(RobotBase* robot: m_robots) {
            if(robot->get_health() > 0) {
                alive += 1;
            }
        }
        return alive;
    }

    void run() {
        int round = 1;
        while (round <= m_cfg.max_rounds) {
            if(count_alive() <= 1) { // game end if 1 or less robots alive
                for(RobotBase* robot: m_robots) {
                    if(robot->get_health() > 0) {
                        std::cout << robot->m_name << " is the winner!\n\n\n\n\n";
                    }
                }
                if(count_alive() == 0) {
                    std::cout << "No robots left alive, no winner!\n\n\n\n\n";
                }
                std::cout << "Game over\n\n\n\n\n";
                return;
            }

            std::cout << "\n=========== starting round " << round << " ===========\n";
            print_board();   

            for (RobotBase* robot : m_robots) { // each robots turn
                if(robot->get_health() <= 0) {
                    std::cout << robot->m_name << " is out!\n";
                    continue;
                }

                std::cout << robot->print_stats() << "\n";

                int radar_dir;
                robot->get_radar_direction(radar_dir);
                std::vector<RadarObj> seen = scan(robot, radar_dir);
                std::cout << "  radar sees " << seen.size() << " things\n";
                robot->process_radar_results(seen);

                int shot_row, shot_col;
                if (robot->get_shot_location(shot_row, shot_col)) {
                    std::cout << "  shoots at (" << shot_row << "," << shot_col << ")\n\n\n\n\n\n";
                    if (in_bounds(shot_row, shot_col)) {
                        switch (robot->get_weapon()) {
                            case railgun:      fire_railgun(robot, shot_row, shot_col);      break;
                            case hammer:       fire_hammer(robot, shot_row, shot_col);       break;
                            case flamethrower: fire_flamethrower(robot, shot_row, shot_col); break;
                            case grenade:      fire_grenade(robot, shot_row, shot_col);      break;
                        }
                    }
                } else {
                    int move_dir, move_dist;
                    robot->get_move_direction(move_dir, move_dist);
                    std::cout << "  wants to move dir " << move_dir << " dist " << move_dist << "\n";
                    handle_move(robot, move_dir, move_dist);
                }

                if (m_cfg.live) {
                    std::this_thread::sleep_for(std::chrono::duration<double>(m_cfg.sleep_interval));
                }
            }

            round++;
        }
        std::cout << "Max rounds reached, game over\n\n\n\n\n";
    }


    bool in_bounds(int row, int col) {
        if(row >= 0 && row <= m_cfg.height-1 && col >= 0 && col <= m_cfg.width-1) {
            return true; }
        return false;
    }

    std::vector<RadarObj> scan(RobotBase* robot, int dir) {
        std::vector<RadarObj> seen;
        int row, col;
        robot->get_current_location(row, col);

        if (dir == 0) {
            for (int d = 1; d <= 8; ++d) {
                int r = row + directions[d].first;
                int c = col + directions[d].second;
                if(in_bounds(r, c) && get_cell(r,c) != '.') {
                    seen.push_back(RadarObj(get_cell(r,c), r, c));
                }
            }
        } else {
            int dr = directions[dir].first;
            int dc = directions[dir].second;
            int side_r = dc;     // sideways direction
            int side_c = -dr;

            for (int k = 1; ; ++k) {
                int cr = row + k * dr;     // center of this step
                int cc = col + k * dc;
                if (!in_bounds(cr, cc)) {
                    break;                 // hit the edge: stop the ray
                }

                int cells_r[3] = { cr - side_r, cr, cr + side_r };
                int cells_c[3] = { cc - side_c, cc, cc + side_c };

                for (int i = 0; i < 3; ++i) {
                    int r = cells_r[i];
                    int c = cells_c[i];
                    if(in_bounds(r, c) && get_cell(r,c) != '.') {
                        if (!(r == row && c == col)) {
                            seen.push_back(RadarObj(get_cell(r,c), r, c));
                        }

                    }
                }
            }
        }
        for (const RadarObj& obj : seen) {
            std::cout << "    saw " << obj.m_type << " at (" << obj.m_row << "," << obj.m_col << ")\n";}
        return seen;
    }

    

    void handle_move(RobotBase* robot, int dir, int dist) {
        if(dist > robot->get_move_speed()) { // if dist is more than max speed, set dist to max speed
            dist = robot->get_move_speed(); }

        if (dir < 1 || dir > 8) {
            return;               // 0 or a bad number: no move
        }

        int row, col;
        robot->get_current_location(row, col);

        for (int step = 0; step < dist; ++step) {
            int next_r = row + directions[dir].first;
            int next_c = col + directions[dir].second;

            if(!in_bounds(next_r, next_c)) {
                break;
            }

            char cell = get_cell(next_r, next_c);
            if(cell == 'M' || cell == 'R' || cell == 'X') {
                break;
            }

            // the step is OK: leave the old cell, enter the new one
            set_cell(row, col, m_terrain[row * m_cfg.width + col]);
            set_cell(next_r, next_c, 'R');
            row = next_r;
            col = next_c;
        
            if(cell == 'P') {
                robot->disable_movement();
                std::cout << robot->m_name << " Fell into a pit!! \n\n\n"; /////////////////////// REMOVE REMOVE REMOVE REMOVE REMOVE
                break;
            }

            if (cell == 'F') {
                robot->move_to(row, col);          // so a death marks the right spot
                apply_damage(robot, 30, 50);
                std::cout << robot->m_name << " got Flamed!!!\n\n\n";
                if(robot->get_health() <= 0) {
                    break;
                }
            }
        }

        robot->move_to(row, col);   // tell the robot where it ended up
        std::cout << "  moved to (" << row << "," << col << ")\n";
    }


    void apply_damage(RobotBase* target, int lo, int hi) {
        int dmg = lo + rand() % (hi - lo + 1);
        int armor = target->get_armor();
        dmg = dmg * (10 - armor) / 10;
        target->take_damage(dmg);
        target->reduce_armor(1);
        std::cout << "  " << target->m_name << " takes " << dmg << " damage\n";

        if (target->get_health() <= 0) {
            int r, c;
            target->get_current_location(r, c);
            set_cell(r,c,'X');
            m_terrain[r * m_cfg.width + c] = '.';
            std::cout << "  " << target->m_name << " is destroyed!\n";
        }
    }

    // damage whatever robot is at (r, c), excluding the shooter
    void hit_cell(RobotBase* shooter, int r, int c, int lo, int hi) {
        if (!in_bounds(r, c)) return;          // off the board
        if (get_cell(r, c) != 'R') return;     // no robot there
        RobotBase* target = robot_at(r, c);
        if (target == nullptr || target == shooter) return;   // shooter itself?
        apply_damage(target, lo, hi);
    }


    void fire_railgun(RobotBase* robot, int target_r, int target_c) {
        int row, col;
        robot->get_current_location(row, col);
        int dr = target_r - row;
        int dc = target_c - col;
        int n = std::max(std::abs(dr), std::abs(dc));   // steps to reach target
        if (n == 0) return;                             // shooting itself: ignore

        for (int k = 1; ; ++k) {
            int r = row + (int)std::round(k * dr / (double)n);
            int c = col + (int)std::round(k * dc / (double)n);
            if (!in_bounds(r, c)) break;               // railgun goes to the edge
            hit_cell(robot, r, c, 10, 20);
        }
    }

    void fire_hammer(RobotBase* robot, int target_r, int target_c) {
        int row, col;
        robot->get_current_location(row, col);
        int dr = target_r - row;
        int dc = target_c - col;
        int n = std::max(std::abs(dr), std::abs(dc));
        if (n == 0) return;
        int r = row + (int)std::round(dr / (double)n);   // k = 1 only run 1 time unlike in railgun
        int c = col + (int)std::round(dc / (double)n);
        hit_cell(robot, r, c, 50, 60);
    }

    void fire_grenade(RobotBase* robot, int target_r, int target_c) {
        if(robot->get_grenades() <= 0) {
            std::cout << "out of grenades\n";
            return;
        }
        robot->decrement_grenades();
        for (int r = target_r - 1; r <= target_r + 1; ++r) {
            for (int c = target_c - 1; c <= target_c + 1; ++c) {
                hit_cell(robot, r, c, 10, 40);
            }
        }
    }

    void fire_flamethrower(RobotBase* robot, int target_r, int target_c) {
        int row, col;
        robot->get_current_location(row, col);
        int dr = target_r - row;
        int dc = target_c - col;
        int n = std::max(std::abs(dr), std::abs(dc));
        if (n == 0) return;

        bool mostly_vertical = std::abs(dr) >= std::abs(dc);

        for (int k = 1; k <= 4; ++k) {
            int r = row + (int)std::round(k * dr / (double)n);
            int c = col + (int)std::round(k * dc / (double)n);

            hit_cell(robot, r, c, 30, 50);              // center
            if (mostly_vertical) {
                hit_cell(robot, r, c-1, 30, 50);
                hit_cell(robot, r, c+1, 30, 50);
            } else {
                hit_cell(robot, r-1, c, 30, 50);
                hit_cell(robot, r+1, c, 30, 50);
            }
        }
    }
};




//#########################################################################//
int main(int argc, char* argv[]) {
    if (argc < 2) { // Read the config file from the command line
        std::cerr << "usage: ./RobotWarz config.txt\n";
        return 1;
    }
    srand(time(nullptr)); // seed the random number generator
    Config cfg = load_config(argv[1]);
    Arena arena(cfg);
    arena.place_traps();
    arena.load_robots();
    for(RobotBase* r : arena.m_robots) {
        std::cout << r->print_stats() << "\n";
    }

    arena.run();
    return 0;
}