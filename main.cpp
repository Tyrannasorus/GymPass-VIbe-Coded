#include <iostream>
#include <string>
#include <iomanip>
#include <cmath>
#include <thread>
#include <chrono>
#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <limits>
#include <locale>
#include <sstream>
#include <mutex>
#include <atomic>
#define WIN32_LEAN_AND_MEAN

#ifdef _WIN32
#include <windows.h>
#include <conio.h>
#endif

using namespace std;
namespace fs = std::filesystem;

struct Customer {
    int id;
    string name;
    string email;
    string phone;
};

struct Order {
    int orderId;
    int customerId;
    string plan;
    double amount;
};

const int MAX_CUSTOMERS = 100;
const int MAX_ORDERS = 200;

mutex gIoMutex;
mutex gPhaseMutex;

class CommaNumPunct : public numpunct<char> {
protected:
    char do_thousands_sep() const override { return ','; }
    string do_grouping() const override { return "\3"; }
};

string formatAmount(double value, int decimals = 2) {
    ostringstream oss;
    oss.imbue(locale(oss.getloc(), new CommaNumPunct()));
    oss << fixed << setprecision(decimals) << value;
    return oss.str();
}

fs::path getExecutableDir() {
#ifdef _WIN32
    char buffer[MAX_PATH];
    DWORD len = GetModuleFileNameA(nullptr, buffer, MAX_PATH);
    if (len > 0 && len < MAX_PATH) {
        return fs::path(buffer).parent_path();
    }
#endif
    return fs::current_path();
}

const fs::path DB_DIR = getExecutableDir();
const fs::path CUSTOMERS_FILE = DB_DIR / "customers.txt";
const fs::path ORDERS_FILE = DB_DIR / "orders.txt";

void initConsole() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
}

void enableAnsiAndHideCursor() {
#ifdef _WIN32
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut != INVALID_HANDLE_VALUE) {
        DWORD dwMode = 0;
        if (GetConsoleMode(hOut, &dwMode)) {
            dwMode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;
            SetConsoleMode(hOut, dwMode);
        }
        CONSOLE_CURSOR_INFO cursorInfo;
        if (GetConsoleCursorInfo(hOut, &cursorInfo)) {
            cursorInfo.bVisible = false;
            SetConsoleCursorInfo(hOut, &cursorInfo);
        }
    }
#else
    cout << "\033[?25l";
#endif
}

string Gradient(const string& text, double phase, int& charOffset) {
    ostringstream out;
    int n = static_cast<int>(text.size());
    int i = 0;

    while (i < n) {
        unsigned char c = static_cast<unsigned char>(text[i]);
        int charLen = 1;
        if ((c & 0xE0) == 0xC0) charLen = 2;
        else if ((c & 0xF0) == 0xE0) charLen = 3;
        else if ((c & 0xF8) == 0xF0) charLen = 4;

        if (i + charLen > n) {
            charLen = 1;
        }

        double wave = (sin((charOffset * 0.06) - phase) + 1.0) / 2.0;
        (void)wave;
        int r = 255;
        int g = 255;
        int b = 255;
        out << "\033[38;2;" << r << ";" << g << ";" << b << "m" << text.substr(i, charLen);

        i += charLen;
        charOffset++;
    }

    out << "\033[0m";
    return out.str();
}

void printGradientBlock(const string& block, double phase) {
    lock_guard<mutex> lock(gIoMutex);
    int offset = 0;
    cout << Gradient(block, phase, offset) << flush;
}

void clearScreen() {
#ifdef _WIN32
    system("cls");
#else
    system("clear");
#endif
}

void ensureStorageReady() {
    error_code ec;
    if (!DB_DIR.empty() && !fs::exists(DB_DIR, ec)) {
        fs::create_directories(DB_DIR, ec);
    }
}

bool customerIdExists(const Customer customers[], int count, int id) {
    for (int i = 0; i < count; i++) {
        if (customers[i].id == id) {
            return true;
        }
    }
    return false;
}

bool orderIdExists(const Order orders[], int orderCount, int id) {
    for (int i = 0; i < orderCount; i++) {
        if (orders[i].orderId == id) {
            return true;
        }
    }
    return false;
}

int generate4DigitCustomerId(const Customer customers[], int count) {
    int id = 0;
    do {
        id = 1000 + (rand() % 9000);
    } while (customerIdExists(customers, count, id));
    return id;
}

int generate4DigitOrderId(const Order orders[], int orderCount) {
    int id = 0;
    do {
        id = 1000 + (rand() % 9000);
    } while (orderIdExists(orders, orderCount, id));
    return id;
}

void saveCustomers(const Customer customers[], int count) {
    ensureStorageReady();
    ofstream file(CUSTOMERS_FILE);

    if (!file) {
        cout << "Error: Failed to save customer data to " << CUSTOMERS_FILE << "\n";
        return;
    }

    for (int i = 0; i < count; i++) {
        file << customers[i].id << "\n";
        file << customers[i].name << "\n";
        file << customers[i].email << "\n";
        file << customers[i].phone << "\n";
    }

    file.close();
}

void loadCustomers(Customer customers[], int& count) {
    count = 0;
    ifstream file(CUSTOMERS_FILE);

    if (!file) {
        return;
    }

    while (count < MAX_CUSTOMERS) {
        Customer c;

        if (!(file >> c.id)) {
            break;
        }

        file.ignore(numeric_limits<streamsize>::max(), '\n');

        if (!getline(file, c.name) ||
            !getline(file, c.email) ||
            !getline(file, c.phone)) {
            break;
        }

        customers[count] = c;
        count++;
    }

    file.close();
}

void saveOrders(const Order orders[], int orderCount) {
    ensureStorageReady();
    ofstream file(ORDERS_FILE);

    if (!file) {
        cout << "Error: Failed to save order data to " << ORDERS_FILE << "\n";
        return;
    }

    for (int i = 0; i < orderCount; i++) {
        file << orders[i].orderId << ":"
             << orders[i].customerId << ":"
             << orders[i].plan << ":"
             << fixed << setprecision(2)
             << orders[i].amount << "\n";
    }

    file.close();
}

void loadOrders(Order orders[], int& orderCount, double& totalSales) {
    orderCount = 0;
    totalSales = 0.0;

    ifstream file(ORDERS_FILE);
    if (!file) {
        return;
    }

    string line;
    while (orderCount < MAX_ORDERS && getline(file, line)) {
        if (line.empty()) {
            continue;
        }

        istringstream iss(line);
        Order o;
        char sep1 = 0;
        char sep2 = 0;

        if ((iss >> o.orderId >> sep1) && sep1 == ':' &&
            (iss >> o.customerId >> sep2) && sep2 == ':' &&
            getline(iss, o.plan, ':') &&
            !o.plan.empty() &&
            (iss >> o.amount) &&
            !isnan(o.amount) && !isinf(o.amount)) {
            orders[orderCount] = o;
            orderCount++;
            totalSales += o.amount;
        }
    }

    file.close();
}

bool customerExists(const Customer customers[], int count, int customerId) {
    return customerIdExists(customers, count, customerId);
}

bool selectPlan(string& outPlan, double& outAmount) {
    const double MONTHLY_PRICE     = 999.00;
    const double QUARTERLY_PRICE   = 8500.00;
    const double SEMI_ANNUAL_PRICE = 11500.00;
    const double ANNUAL_PRICE      = 29499.00;

    while (true) {
        ostringstream menu;
        menu << "\n";
        menu << "                            ╔═════════════════════════════════╦══════════════════════════════╗\n";
        menu << "                            ║ [01]  [ P999 ] - Monthly        ║ [02] [ P8,500 ]  - Quarterly ║\n";
        menu << "                            ╠═════════════════════════════════╬══════════════════════════════╣\n";
        menu << "                            ║ [03]  [ P11,500 ] - Semi-Annual ║ [04] [ P29,499 ] - Annualy   ║\n";
        menu << "                            ╚═════════════════════════════════╩══════════════════════════════╝\n";
        menu << "                                   ╔════════════════════════════════════════════════╗\n";
        menu << "                                   ║   [✓] 24/7 secure access to all gyms           ║\n";
        menu << "                                   ║   [✓] Track your progress through app          ║\n";
        menu << "                                   ║   [✓] Access to Apple Fitness+ for free        ║\n";
        menu << "                                   ║   [✓] Personalized plans from expert coaches   ║\n";
        menu << "                                   ╚════════════════════════════════════════════════╝\n\n";
        menu << "Select a plan [0 to cancel]: ";

        printGradientBlock(menu.str(), 0.5);

        int planChoice;
        if (!(cin >> planChoice)) {
            cin.clear();
            cin.ignore(numeric_limits<streamsize>::max(), '\n');
            printGradientBlock("Invalid input. Please enter a number (1-4).\n", 0.5);
            continue;
        }
        cin.ignore(numeric_limits<streamsize>::max(), '\n');

        if (planChoice == 0) {
            return false;
        } else if (planChoice == 1) {
            outPlan = "Monthly";
            outAmount = MONTHLY_PRICE;
            return true;
        } else if (planChoice == 2) {
            outPlan = "Quarterly";
            outAmount = QUARTERLY_PRICE;
            return true;
        } else if (planChoice == 3) {
            outPlan = "Semi-Annual";
            outAmount = SEMI_ANNUAL_PRICE;
            return true;
        } else if (planChoice == 4) {
            outPlan = "Annualy";
            outAmount = ANNUAL_PRICE;
            return true;
        } else {
            printGradientBlock("Invalid plan option. Please choose 01, 02, 03, or 04.\n", 0.5);
        }
    }
}

string buildStatsBar(int customerCount, int orderCount, double totalSales) {
    ostringstream oss;
    oss << " "
        << "Customers: " << customerCount
        << " | Total Orders: " << orderCount
        << " | Sales: " << "P" << formatAmount(totalSales) << "\n\n";
    return oss.str();
}

void printStatsBar(int customerCount, int orderCount, double totalSales) {
    cout << buildStatsBar(customerCount, orderCount, totalSales) << flush;
}

extern "C" void ctypes_print_stats(int customerCount, int orderCount, double totalSales) {
    printStatsBar(customerCount, orderCount, totalSales);
}

string buildCustomerOrdersTable(const Customer customers[], int customerCount,
                               const Order orders[], int orderCount) {
    const string pad(33, ' ');
    ostringstream out;
    out << "\n" << pad << "╔══════════════════════╦════════════╦═════════════╗\n";
    out << pad << "║ " << left << setw(20) << "Name"
        << " ║ " << left << setw(10) << "Order_ID"
        << " ║ " << left << setw(11) << "Status" << " ║\n";
    out << pad << "╠══════════════════════╬════════════╬═════════════╣\n";

    for (int i = 0; i < customerCount; i++) {
        bool hasOrder = false;
        string shortName = customers[i].name.substr(0, 20);

        for (int j = 0; j < orderCount; j++) {
            if (orders[j].customerId == customers[i].id) {
                hasOrder = true;
                string orderIdStr = "#" + to_string(orders[j].orderId);

                out << pad << "║ " << left << setw(20) << shortName
                    << " ║ " << left << setw(10) << orderIdStr
                    << " ║ " << left << setw(11) << "At Ease" << " ║\n";
            }
        }

        if (!hasOrder) {
            out << pad << "║ " << left << setw(20) << shortName
                << " ║ " << left << setw(10) << "None"
                << " ║ " << left << setw(11) << "At Ease" << " ║\n";
        }
    }

    out << pad << "╚══════════════════════╩════════════╩═════════════╝\n";
    return out.str();
}

void printCustomerOrdersTable(const Customer customers[], int customerCount,
                              const Order orders[], int orderCount) {
    printGradientBlock(buildCustomerOrdersTable(customers, customerCount, orders, orderCount), 0.5);
}

string buildMainMenuScreen(int customerCount, int orderCount, double totalSales, const string& typedBuffer) {
    ostringstream out;
    out << "════════════════════════════════════════════════════════════════════════════════════════════════════════════════════════\n";
    out << "                                             CUSTOMER MANAGEMENT SYSTEM                                                 \n";
    out << "════════════════════════════════════════════════════════════════════════════════════════════════════════════════════════\n";
    out << buildStatsBar(customerCount, orderCount, totalSales);
    out << "                                      ╔═════════════════════╦═════════════════════╗\n";
    out << "                                      ║ [01] Register Form  ║ [02] Customer List  ║\n";
    out << "                                      ╠═════════════════════╬═════════════════════╣\n";
    out << "                                      ║ [03] Customer Query ║ [04] Add Amount     ║\n";
    out << "                                      ╠═════════════════════╬═════════════════════╣\n";
    out << "                                      ║ [05] Order List     ║ [06] Exit           ║\n";
    out << "                                      ╚═════════════════════╩═════════════════════╝\n\n";
    out << "┌──(@ahihi) ~ </>\n";
    out << "└─>" << typedBuffer << "\033\t";
    return out.str();
}

void pauseScreen(bool countdown = false) {
    if (countdown) {
        printGradientBlock("\n", 0.5);
        for (int sec = 4; sec >= 1; --sec) {
            ostringstream msg;
            msg << "\rResetting in " << sec << "...";
            printGradientBlock(msg.str(), 0.5);

            auto stepDeadline = chrono::steady_clock::now() + chrono::seconds(1);
            while (chrono::steady_clock::now() < stepDeadline) {
#ifdef _WIN32
                if (_kbhit()) {
                    int ch = _getch();
                    if (ch == '\r' || ch == '\n') {
                        printGradientBlock("\n", 0.5);
                        return;
                    }
                }
#endif
                this_thread::sleep_for(chrono::milliseconds(50));
            }
        }
        printGradientBlock("\n", 0.5);
        return;
    }

    printGradientBlock("\nPress Enter to continue...", 0.5);
#ifdef _WIN32
    while (true) {
        if (_kbhit()) {
            int ch = _getch();
            if (ch == '\r' || ch == '\n') {
                break;
            }
        }
        this_thread::sleep_for(chrono::milliseconds(30));
    }
#else
    cin.get();
#endif
}

int main() {
    initConsole();
    enableAnsiAndHideCursor();
    srand(static_cast<unsigned int>(time(nullptr)));

    Customer customers[MAX_CUSTOMERS];
    Order orders[MAX_ORDERS];

    int customerCount = 0;
    int orderCount = 0;
    double totalSales = 0.0;

    loadCustomers(customers, customerCount);
    loadOrders(orders, orderCount, totalSales);

    double phase = 0.0;

    while (true) {
        atomic<bool> stopAnim{false};
        string typedInput;
        mutex inputMutex;
        bool validChoice = false;
        int choice = 0;

        thread animThread([&]() {
            while (!stopAnim.load()) {
                string currentTyped;
                {
                    lock_guard<mutex> lk(inputMutex);
                    currentTyped = typedInput;
                }
                double currentPhase = 0.0;
                {
                    lock_guard<mutex> plk(gPhaseMutex);
                    currentPhase = phase;
                    phase += 0.14;
                }
                string frame = buildMainMenuScreen(customerCount, orderCount, totalSales, currentTyped);
                {
                    lock_guard<mutex> ioLock(gIoMutex);
                    cout << "\033[H";
                    int offset = 0;
                    cout << Gradient(frame, currentPhase, offset) << flush;
                }
                this_thread::sleep_for(chrono::milliseconds(60));
            }
        });

        {
            lock_guard<mutex> ioLock(gIoMutex);
            clearScreen();
        }

        while (true) {
#ifdef _WIN32
            if (_kbhit()) {
                int ch = _getch();
                if (ch == 0 || ch == 224) {
                    _getch();
                    continue;
                }

                if (ch == '\r' || ch == '\n') {
                    string raw;
                    {
                        lock_guard<mutex> lk(inputMutex);
                        raw = typedInput;
                    }
                    try {
                        size_t idx = 0;
                        int parsed = stoi(raw, &idx);
                        if (!raw.empty() && idx == raw.size()) {
                            choice = parsed;
                            validChoice = true;
                            stopAnim.store(true);
                            break;
                        }
                    } catch (...) {
                    }
                    {
                        lock_guard<mutex> lk(inputMutex);
                        typedInput.clear();
                    }
                } else if (ch == 8 || ch == 127) {
                    lock_guard<mutex> lk(inputMutex);
                    if (!typedInput.empty()) {
                        typedInput.pop_back();
                    }
                } else if (ch >= 32 && ch <= 126) {
                    lock_guard<mutex> lk(inputMutex);
                    typedInput.push_back(static_cast<char>(ch));
                }
            }
            this_thread::sleep_for(chrono::milliseconds(20));
#else
            stopAnim.store(true);
            if (animThread.joinable()) {
                animThread.join();
            }
            if (cin >> choice) {
                cin.ignore(numeric_limits<streamsize>::max(), '\n');
                validChoice = true;
            } else {
                cin.clear();
                cin.ignore(numeric_limits<streamsize>::max(), '\n');
            }
            break;
#endif
        }

        stopAnim.store(true);
        if (animThread.joinable()) {
            animThread.join();
        }

        double screenPhase = 0.0;
        {
            lock_guard<mutex> plk(gPhaseMutex);
            screenPhase = phase;
        }

        {
            lock_guard<mutex> ioLock(gIoMutex);
            clearScreen();
        }

        if (!validChoice) {
            printGradientBlock("Invalid input. Please enter a number.\n", screenPhase);
            pauseScreen();
            continue;
        }

        if (choice == 1) {
            if (customerCount >= MAX_CUSTOMERS) {
                printGradientBlock("Customer log is full.\n", screenPhase);
            } else {
                Customer c;
                c.id = generate4DigitCustomerId(customers, customerCount);

                printGradientBlock("Fullname: ", screenPhase);
                getline(cin, c.name);

                printGradientBlock("Email: ", screenPhase);
                getline(cin, c.email);

                printGradientBlock("Phone: ", screenPhase);
                getline(cin, c.phone);

                string selectedPlan;
                double planAmount = 0.0;

                if (!selectPlan(selectedPlan, planAmount)) {
                    printGradientBlock("\nPlan selection cancelled. Customer not registered.\n", screenPhase);
                    pauseScreen();
                    continue;
                }

                customers[customerCount] = c;
                customerCount++;
                saveCustomers(customers, customerCount);
                loadCustomers(customers, customerCount);

                if (orderCount < MAX_ORDERS) {
                    Order o;
                    o.orderId = generate4DigitOrderId(orders, orderCount);
                    o.customerId = c.id;
                    o.plan = selectedPlan;
                    o.amount = planAmount;

                    orders[orderCount] = o;
                    orderCount++;
                    saveOrders(orders, orderCount);
                    loadOrders(orders, orderCount, totalSales);

                    ostringstream summary;
                    summary << "\nCustomer added successfully!\n"
                            << "Customer ID: #" << c.id << "\n"
                            << "Selected Plan: " << o.plan << " - P"
                            << formatAmount(o.amount) << "\n";
                    printGradientBlock(summary.str(), screenPhase);
                } else {
                    printGradientBlock("\nCustomer added (#" + to_string(c.id) + "), but order log is full.\n", screenPhase);
                }
            }

            pauseScreen();
        } else if (choice == 2) {
            if (customerCount == 0) {
                printGradientBlock("No customers in the log.\n", screenPhase);
            } else {
                ostringstream header;
                header << "════════════════════════════════════════════════════════════════════════════════════════════════════════════════════════\n"
                       << "                                             CUSTOMER LIST                                                              \n"
                       << "════════════════════════════════════════════════════════════════════════════════════════════════════════════════════════\n";
                printGradientBlock(header.str(), screenPhase);
                printCustomerOrdersTable(customers, customerCount, orders, orderCount);
            }

            pauseScreen();
        } else if (choice == 3) {
            int targetId;
            bool found = false;

            printGradientBlock("Enter customer ID to search: ", screenPhase);
            if (!(cin >> targetId)) {
                cin.clear();
                cin.ignore(numeric_limits<streamsize>::max(), '\n');
                printGradientBlock("\nInvalid ID input.\n", screenPhase);
                pauseScreen();
                continue;
            }
            cin.ignore(numeric_limits<streamsize>::max(), '\n');

            for (int i = 0; i < customerCount; i++) {
                if (customers[i].id == targetId) {
                    ostringstream details;
                    details << "\n===== CUSTOMER DETAILS =====\n"
                            << "ID: " << customers[i].id << "\n"
                            << "Name: " << customers[i].name << "\n"
                            << "Email: " << customers[i].email << "\n"
                            << "Phone: " << customers[i].phone << "\n";
                    printGradientBlock(details.str(), screenPhase);
                    found = true;
                    break;
                }
            }

            if (!found) {
                printGradientBlock("\nCustomer with ID #" + to_string(targetId) + " not found.\n", screenPhase);
            }

            pauseScreen();
        } else if (choice == 4) {
            if (orderCount >= MAX_ORDERS) {
                printGradientBlock("Order log is full.\n", screenPhase);
            } else if (customerCount == 0) {
                printGradientBlock("Add a customer first before creating an order.\n", screenPhase);
            } else {
                int custId;
                string selectedPlan = "Custom";
                double amount = 0.0;

                printGradientBlock("Enter existing Customer ID: ", screenPhase);
                if (!(cin >> custId)) {
                    cin.clear();
                    cin.ignore(numeric_limits<streamsize>::max(), '\n');
                    printGradientBlock("\nInvalid Customer ID.\n", screenPhase);
                    pauseScreen();
                    continue;
                }
                cin.ignore(numeric_limits<streamsize>::max(), '\n');

                if (!customerExists(customers, customerCount, custId)) {
                    printGradientBlock("\nCustomer #" + to_string(custId) + " does not exist.\n", screenPhase);
                    pauseScreen();
                    continue;
                }

                printGradientBlock("\nUse a membership plan? (1 = Select Plan [01-04], 2 = Enter Custom Amount): ", screenPhase);
                int mode;
                if (!(cin >> mode) || (mode != 1 && mode != 2)) {
                    cin.clear();
                    cin.ignore(numeric_limits<streamsize>::max(), '\n');
                    printGradientBlock("\nInvalid selection.\n", screenPhase);
                    pauseScreen();
                    continue;
                }
                cin.ignore(numeric_limits<streamsize>::max(), '\n');

                if (mode == 1) {
                    if (!selectPlan(selectedPlan, amount)) {
                        printGradientBlock("\nCancelled.\n", screenPhase);
                        pauseScreen();
                        continue;
                    }
                } else {
                    printGradientBlock("Enter order amount: ", screenPhase);
                    if (!(cin >> amount) || amount < 0) {
                        cin.clear();
                        cin.ignore(numeric_limits<streamsize>::max(), '\n');
                        printGradientBlock("\nInvalid order amount.\n", screenPhase);
                        pauseScreen();
                        continue;
                    }
                    cin.ignore(numeric_limits<streamsize>::max(), '\n');
                }

                Order o;
                o.orderId = generate4DigitOrderId(orders, orderCount);
                o.customerId = custId;
                o.plan = selectedPlan;
                o.amount = amount;

                orders[orderCount] = o;
                orderCount++;

                saveOrders(orders, orderCount);
                loadOrders(orders, orderCount, totalSales);

                ostringstream savedMsg;
                savedMsg << "\nOrder saved successfully!\n"
                         << "Order ID: #" << o.orderId << "\n"
                         << "Plan: " << o.plan << "\n"
                         << "Amount: " << formatAmount(o.amount) << "\n";
                printGradientBlock(savedMsg.str(), screenPhase);
            }

            pauseScreen();
        } else if (choice == 5) {
            if (orderCount == 0) {
                printGradientBlock("No orders saved yet.\n", screenPhase);
            } else {
                ostringstream listOut;
                listOut << "===== ORDER LIST (Total Orders: " << orderCount
                        << " | Sales: " << formatAmount(totalSales) << ") =====\n\n";

                for (int i = 0; i < orderCount; i++) {
                    listOut << "Order ID: #" << orders[i].orderId << "\n"
                            << "Customer ID: #" << orders[i].customerId << "\n"
                            << "Plan: " << orders[i].plan << "\n"
                            << "Amount: " << formatAmount(orders[i].amount) << "\n"
                            << "-------------------------\n";
                }
                printGradientBlock(listOut.str(), screenPhase);
            }

            pauseScreen();
        } else if (choice == 6) {
            printGradientBlock("Exiting...\n", screenPhase);
            break;
        } else {
            printGradientBlock("Invalid option. Try again.\n", screenPhase);
            pauseScreen();
        }
    }

    return 0;
}
