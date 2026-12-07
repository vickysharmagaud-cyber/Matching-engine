// Demo / CLI for the matching engine.
//
//   matching_engine_demo            run the worked example from the README
//   matching_engine_demo <file>     replay commands from a file (or "-" for stdin)
//
// Command format (one per line, '#' starts a comment):
//   BUY    <id> <price> <qty>
//   SELL   <id> <price> <qty>
//   CANCEL <id>
//   MODIFY <id> <newPrice> <newQty>
//   BOOK
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "MatchingEngine.h"

using namespace me;

namespace {

void printTrades(const MatchingEngine& engine, std::size_t from) {
    for (std::size_t i = from; i < engine.trades().size(); ++i)
        std::cout << "  " << engine.trades()[i] << "\n";
}

void printStats(const EngineStats& s) {
    std::cout << "received=" << s.ordersReceived << " accepted=" << s.ordersAccepted
              << " rejected=" << s.ordersRejected << " cancels=" << s.cancels
              << " modifies=" << s.modifies << " trades=" << s.trades << " volume=" << s.volume
              << "\n";
}

int runDemo() {
    std::cout << "Worked example: A buy 10@100, B buy 5@99, C sell 6@100, D sell 8@101\n\n";
    MatchingEngine engine;
    struct Row { Order o; const char* name; };
    const Row rows[] = {
        {Order(1, Side::Buy, priceFromDouble(100), 10), "A"},
        {Order(2, Side::Buy, priceFromDouble(99), 5), "B"},
        {Order(3, Side::Sell, priceFromDouble(100), 6), "C"},
        {Order(4, Side::Sell, priceFromDouble(101), 8), "D"},
    };
    for (const auto& r : rows) {
        const std::size_t before = engine.trades().size();
        std::cout << "Order " << r.name << " (" << toString(r.o.side) << " " << r.o.quantity
                  << " @ " << priceToString(r.o.price) << ")\n";
        engine.submit(r.o);
        printTrades(engine, before);
    }
    std::cout << "\n" << engine.book().toString() << "\n";
    printStats(engine.stats());
    return 0;
}

int runReplay(std::istream& in) {
    MatchingEngine engine;
    std::string line;
    std::size_t lineNo = 0;
    while (std::getline(in, line)) {
        ++lineNo;
        if (auto hash = line.find('#'); hash != std::string::npos) line.erase(hash);
        std::istringstream ss(line);
        std::string cmd;
        if (!(ss >> cmd)) continue;

        const std::size_t before = engine.trades().size();
        if (cmd == "BUY" || cmd == "SELL") {
            OrderId id; double price; Quantity qty;
            if (!(ss >> id >> price >> qty)) { std::cerr << "line " << lineNo << ": bad order\n"; continue; }
            auto r = engine.submit(Order(id, cmd == "BUY" ? Side::Buy : Side::Sell, priceFromDouble(price), qty));
            if (!r.accepted) std::cout << "REJECT " << id << ": " << toString(r.reason) << "\n";
        } else if (cmd == "CANCEL") {
            OrderId id;
            if (!(ss >> id)) { std::cerr << "line " << lineNo << ": bad cancel\n"; continue; }
            if (!engine.cancel(id)) std::cout << "REJECT cancel " << id << ": UnknownOrder\n";
        } else if (cmd == "MODIFY") {
            OrderId id; double price; Quantity qty;
            if (!(ss >> id >> price >> qty)) { std::cerr << "line " << lineNo << ": bad modify\n"; continue; }
            auto r = engine.modify(id, priceFromDouble(price), qty);
            if (!r.accepted) std::cout << "REJECT modify " << id << ": " << toString(r.reason) << "\n";
        } else if (cmd == "BOOK") {
            std::cout << engine.book().toString();
        } else {
            std::cerr << "line " << lineNo << ": unknown command '" << cmd << "'\n";
        }
        printTrades(engine, before);
    }
    std::cout << "\nFinal state:\n" << engine.book().toString();
    printStats(engine.stats());
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) return runDemo();
    const std::string path = argv[1];
    if (path == "-") return runReplay(std::cin);
    std::ifstream file(path);
    if (!file) { std::cerr << "cannot open " << path << "\n"; return 1; }
    return runReplay(file);
}
