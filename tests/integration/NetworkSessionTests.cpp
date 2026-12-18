#include "platform/NetworkObservationReader.h"
#include "support/CoreFixtures.h"

namespace
{
MIB_IF_ROW2 InterfaceRow(unsigned id, const wchar_t* alias)
{
    MIB_IF_ROW2 row{};
    row.InterfaceGuid.Data1 = id;
    row.InterfaceLuid.Value = id;
    row.OperStatus = IfOperStatusUp;
    row.InterfaceAndOperStatusFlags.HardwareInterface = TRUE;
    wcscpy_s(row.Alias, alias);

    return row;
}
}

TEST_CASE("Enumeration loss resets network selection and sampling together",
          "[integration][network]")
{
    using Rows = std::vector<MIB_IF_ROW2>;
    using namespace std::chrono_literals;
    auto now = std::chrono::steady_clock::time_point{};
    const auto wired = InterfaceRow(1, L"Ethernet");
    const auto wireless = InterfaceRow(2, L"Wi-Fi");
    std::optional<Rows> rows = Rows{wired, wireless};
    NetworkObservationReader reader({[&] {
                                         return rows;
                                     },
                                     [&] {
                                         return ClassicConnectionIds{
                                             true, {wired.InterfaceGuid, wireless.InterfaceGuid}};
                                     },
                                     [&] {
                                         return now;
                                     }});
    winmon::WinMonCore core;
    const winmon::OperatorMenuToggles toggles{};
    core.ObserveNetwork(reader.Read());
    test::RequireRate(core.Sample(), 0, 0);

    const auto menu = core.BeginOperatorMenu(toggles);

    REQUIRE(menu);

    core.CompleteOperatorMenu(test::FindItem(*menu, L"Ethernet").choiceToken);
    now += 1s;
    rows->front().OutOctets = 500;
    rows->back().InOctets = 1000;
    core.ObserveNetwork(reader.Read());
    const auto selected = core.Sample();
    test::RequireRate(selected, 500, 0);

    SECTION("The OS cannot enumerate interfaces")
    {
        rows.reset();
    }
    SECTION("The OS reports no interfaces")
    {
        rows->clear();
    }

    now += 1s;
    const auto lost = reader.Read();

    CHECK(lost.classicClassificationAvailable == rows.has_value());

    core.ObserveNetwork(lost);
    const auto interrupted = core.Sample();
    test::RequireRate(interrupted, 0, 0);

    CHECK(interrupted.networkGeneration == selected.networkGeneration + 1);

    now += 1s;
    rows = Rows{wired, wireless};
    rows->front().OutOctets = 9000;
    core.ObserveNetwork(reader.Read());
    test::RequireRate(core.Sample(), 0, 0);
    const auto recovered = core.BeginOperatorMenu(toggles);

    REQUIRE(recovered);
    CHECK(test::FindItem(*recovered, L"All").checked);
    CHECK_FALSE(test::FindItem(*recovered, L"Ethernet").checked);

    core.CancelOperatorMenu();

    now += 1s;
    rows->front().OutOctets += 100;
    rows->back().InOctets += 250;
    core.ObserveNetwork(reader.Read());
    const auto aggregate = core.Sample();
    test::RequireRate(aggregate, 100, 250);

    CHECK(aggregate.networkGeneration == interrupted.networkGeneration);
}
