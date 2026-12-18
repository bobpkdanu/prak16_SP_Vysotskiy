#include <windows.h>
#include <iostream>
#include <string>

using namespace std;

const wchar_t* START_EVENT = L"Raid16_Start";
const wchar_t* RUN_EVENT = L"Raid16_Run";
const wchar_t* STOP_EVENT = L"Raid16_Stop";

const int MAX_PLAYERS = 10;

struct Bayum
{
    long long health = 2200000;
    int resist = 44;
    int damage = 73843;
    int specialDamage = 150000;
    int attackCooldown = 5;
    int specialCooldown = 10;
};

struct Player
{
    long long health = 500000;
    int damage = 12000;
    int specialDamage = 30000;
    int attackCooldown = 2;
    int specialCooldown = 5;
    int defense = 20;
    int dodgeChance = 15;

    char name[64];
    long long totalDamage = 0;
};

Bayum boss;
Player players[MAX_PLAYERS];

int playerCount = 0;

HANDLE startEvent;
HANDLE runEvent;
HANDLE stopEvent;

HANDLE attackEvents[MAX_PLAYERS];
HANDLE specialEvents[MAX_PLAYERS];

CRITICAL_SECTION cs;

DWORD battleStart = 0;

void Log(string message)
{
    EnterCriticalSection(&cs);

    SYSTEMTIME time;
    GetLocalTime(&time);

    cout << "[" << time.wHour << ":"  << time.wMinute <<
        ":" << time.wSecond << "] "  << message << endl;

    LeaveCriticalSection(&cs);
}

bool WaitStart()
{
    HANDLE events[2] = { stopEvent, startEvent };

    DWORD result = WaitForMultipleObjects(2, events, FALSE, INFINITE);

    return result == WAIT_OBJECT_0 + 1;
}

bool WaitActive()
{
    HANDLE events[2] = { stopEvent, runEvent };

    DWORD result = WaitForMultipleObjects(2, events, FALSE, INFINITE);

    if (result == WAIT_OBJECT_0) return false;

    if (WaitForSingleObject(stopEvent, 50) == WAIT_OBJECT_0) return false;

    return true;
}

bool CheckBattle()
{
    bool finished = false;

    EnterCriticalSection(&cs);

    if (boss.health <= 0)
        finished = true;

    int alive = 0;

    for (int i = 0; i < playerCount; i++)
    {
        if (players[i].health > 0)
            alive++;
    }

    if (alive == 0)
        finished = true;

    LeaveCriticalSection(&cs);

    if (finished)
        SetEvent(stopEvent);

    return finished;
}

void ReceiveAttack(int index, bool special)
{
    HANDLE eventHandle;

    if (special)
        eventHandle = specialEvents[index];
    else
        eventHandle = attackEvents[index];

    if (WaitForSingleObject(eventHandle, 0) != WAIT_OBJECT_0)
        return;

    long long damage = 0;
    bool dodged = false;

    EnterCriticalSection(&cs);

    if (players[index].health > 0)
    {
        if (special) damage = boss.specialDamage;
        else damage = boss.damage;

        if (special)
        {
            int alive = 0;

            for (int i = 0; i < playerCount; i++)
            {
                if (players[i].health > 0)
                    alive++;
            }

            damage = damage * (100 - 5 * (alive - 1)) / 100;
        }

        if (GetTickCount() % 100 < (DWORD)players[index].dodgeChance)
        {
            dodged = true;
        }
        else
        {
            damage = damage * (100 - players[index].defense) / 100;

            players[index].health -= damage;

            if (players[index].health < 0) players[index].health = 0;
        }
    }

    long long hp = players[index].health;

    LeaveCriticalSection(&cs);

    if (dodged)
    {
        Log(string(players[index].name) + " уклонился от атаки");
    }
    else if (damage > 0)
    {
        Log(string(players[index].name) + " получил " + to_string(damage) + " урона.");

        Log(string(players[index].name) + " HP: " + to_string(hp));
    }
}

DWORD WINAPI PlayerThread(LPVOID param)
{
    int index = *(int*)param;

    if (!WaitStart())
        return 0;

    Log(string(players[index].name) + " вступил в бой");

    int attackTimer = 0;
    int specialTimer = 0;

    while (true)
    {
        if (!WaitActive()) break;

        ReceiveAttack(index, false);
        ReceiveAttack(index, true);

        EnterCriticalSection(&cs);

        bool alive = players[index].health > 0;

        LeaveCriticalSection(&cs);

        if (!alive || CheckBattle()) break;

        attackTimer += 50;
        specialTimer += 50;

        if (attackTimer >= players[index].attackCooldown * 1000)
        {
            attackTimer = 0;

            long long damage = 0;
            long long hp = 0;

            EnterCriticalSection(&cs);

            if (boss.health > 0 && players[index].health > 0)
            {
                damage = (long long)players[index].damage * (100 - boss.resist) / 100;

                boss.health -= damage;

                if (boss.health < 0) boss.health = 0;

                players[index].totalDamage += damage;
            }

            hp = boss.health;

            LeaveCriticalSection(&cs);

            if (damage > 0)
            {
                Log(string(players[index].name) + " нанес обычную атаку: " + 
                    to_string(damage) + " урона. Босс HP: " + to_string(hp));
            }
        }

        if (specialTimer >= players[index].specialCooldown * 1000)
        {
            specialTimer = 0;

            long long damage = 0;
            long long hp = 0;

            EnterCriticalSection(&cs);

            if (boss.health > 0 && players[index].health > 0)
            {
                damage = (long long)players[index].specialDamage * (100 - boss.resist) / 100;

                boss.health -= damage;

                if (boss.health < 0) boss.health = 0;

                players[index].totalDamage += damage;
            }

            hp = boss.health;

            LeaveCriticalSection(&cs);

            if (damage > 0)
            {
                Log(string(players[index].name) +
                    " использовал специальную способность: " +
                    to_string(damage) + " урона Босс HP: " +
                    to_string(hp));
            }
        }

        if (CheckBattle())break;
    }

    Log(string(players[index].name) + " завершил бой");

    return 0;
}

DWORD WINAPI BossThread(LPVOID)
{
    if (!WaitStart()) return 0;

    Log("Баюм вступил в бой");

    int attackTimer = 0;
    int specialTimer = 0;

    while (true)
    {
        if (!WaitActive()) break;

        if (CheckBattle())break;

        attackTimer += 50;
        specialTimer += 50;

        if (attackTimer >= boss.attackCooldown * 1000)
        {
            attackTimer = 0;

            EnterCriticalSection(&cs);

            int alive[MAX_PLAYERS];
            int count = 0;

            for (int i = 0; i < playerCount; i++)
            {
                if (players[i].health > 0)
                    alive[count++] = i;
            }

            if (count > 0)
            {
                int target = alive[GetTickCount() % count];

                SetEvent(attackEvents[target]);

                string name = players[target].name;

                LeaveCriticalSection(&cs);

                Log("Екарный бабай Баюм атакует игрока " + name);
            }
            else
            {
                LeaveCriticalSection(&cs);
            }
        }

        if (specialTimer >= boss.specialCooldown * 1000)
        {
            specialTimer = 0;

            EnterCriticalSection(&cs);

            int alive = 0;

            for (int i = 0; i < playerCount; i++)
            {
                if (players[i].health > 0)alive++;
            }

            if (alive > 0)
            {
                for (int i = 0; i < playerCount; i++)
                {
                    if (players[i].health > 0)SetEvent(specialEvents[i]);
                }
            }

            LeaveCriticalSection(&cs);

            Log("Баюм использует массовую атаку");
        }
    }

    Log("Баюм завершил бой");

    return 0;
}

int Server(int count)
{
    playerCount = count;

    startEvent = OpenEvent(SYNCHRONIZE, FALSE, START_EVENT);

    runEvent = OpenEvent(SYNCHRONIZE, FALSE, RUN_EVENT);

    stopEvent = OpenEvent(SYNCHRONIZE, FALSE, STOP_EVENT);

    if (!startEvent || !runEvent || !stopEvent)
    {
        cout << "Ошибка открытия событий" << endl;
        return 1;
    }

    InitializeCriticalSection(&cs);

    for (int i = 0; i < playerCount; i++)
    {
        wchar_t name1[64];
        wchar_t name2[64];

        wsprintfW(name1, L"Raid16_Attack_%d", i);
        wsprintfW(name2, L"Raid16_Special_%d", i);

        attackEvents[i] = CreateEventW(NULL, FALSE, FALSE, name1);

        specialEvents[i] = CreateEventW(NULL, FALSE, FALSE, name2);

        wsprintfA(players[i].name, "Player%d", i + 1);

        if (!attackEvents[i] || !specialEvents[i])
        {
            cout << "Ошибка создания событий игрока" << endl;

            SetEvent(stopEvent);
            SetEvent(startEvent);

            for (int j = 0; j <= i; j++)
            {
                if (attackEvents[j]) CloseHandle(attackEvents[j]);

                if (specialEvents[j]) CloseHandle(specialEvents[j]);
            }

            DeleteCriticalSection(&cs);

            CloseHandle(startEvent);
            CloseHandle(runEvent);
            CloseHandle(stopEvent);

            return 1;
        }
    }

    cout << "Игровой сервер запущен" << endl;
    cout << "Количество игроков: " << playerCount << endl;

    HANDLE threads[MAX_PLAYERS + 1];

    int indexes[MAX_PLAYERS];

    int threadCount = 0;

    for (int i = 0; i < playerCount; i++)
    {
        indexes[i] = i;

        threads[threadCount] = CreateThread(NULL, 0, PlayerThread, &indexes[i], 0, NULL);

        if (threads[threadCount]) threadCount++;
        else SetEvent(stopEvent);
    }

    HANDLE bossThread = CreateThread(NULL, 0, BossThread, NULL, 0, NULL);

    if (bossThread)
    {
        threads[threadCount++] = bossThread;
    }

    else
    {
        SetEvent(stopEvent);
    }

    if(WaitStart()) {
        battleStart = GetTickCount();
    }
    else
    {
        SetEvent(stopEvent);
    }
    if (threadCount > 0)
    {
        WaitForMultipleObjects(threadCount, threads, TRUE, INFINITE);
    }

    DWORD duration = 0;

    if (battleStart != 0) duration = GetTickCount() - battleStart;

    if (boss.health <= 0) cout << "Победили игроки" << endl;
    else cout << "Победил боссик" << endl;

    cout << "Продолжительность: " << duration / 1000 << " секунд" << endl;

    Player sorted[MAX_PLAYERS];

    EnterCriticalSection(&cs);

    for (int i = 0; i < playerCount; i++) sorted[i] = players[i];

    LeaveCriticalSection(&cs);

    for (int i = 0; i < playerCount; i++)
    {
        for (int j = i + 1; j < playerCount; j++)
        {
            if (sorted[j].totalDamage > sorted[i].totalDamage)
            {
                Player temp = sorted[i];
                sorted[i] = sorted[j];
                sorted[j] = temp;
            }
        }
    }

    cout << "Топ 3 пакости по урону:" << endl;

    for (int i = 0; i < playerCount && i < 3; i++)
    {
        cout << i + 1 << ". " << sorted[i].name << " - "  
            << sorted[i].totalDamage << " урона" << endl;
    }

    for (int i = 0; i < threadCount; i++) CloseHandle(threads[i]);

    for (int i = 0; i < playerCount; i++)
    {
        CloseHandle(attackEvents[i]);
        CloseHandle(specialEvents[i]);
    }

    DeleteCriticalSection(&cs);

    CloseHandle(startEvent);
    CloseHandle(runEvent);
    CloseHandle(stopEvent);

    return 0;
}

int Controller()
{
    int count;

    cout << "Введите количество игроков (1-10): ";
    cin >> count;

    if (count < 1 || count > 10)
    {
        cout << "Неверное количество игроков" << endl;
        return 1;
    }

    HANDLE start = CreateEventW( NULL, TRUE, FALSE, START_EVENT);

    HANDLE run = CreateEventW(NULL, TRUE, TRUE, RUN_EVENT);

    HANDLE stop = CreateEventW( NULL, TRUE, FALSE, STOP_EVENT);

    if (!start || !run || !stop)
    {
        cout << "Ошибка создания событий" << endl;
        return 1;
    }

    wchar_t path[MAX_PATH];

    GetModuleFileNameW(NULL, path, MAX_PATH);

    wchar_t commandLine[MAX_PATH + 50];

    wsprintfW(commandLine, L"\"%s\" --server %d", path, count);

    STARTUPINFOW si = {};
    PROCESS_INFORMATION pi = {};

    si.cb = sizeof(si);

    BOOL result = CreateProcessW(NULL, commandLine, NULL, NULL, FALSE, CREATE_NEW_CONSOLE, NULL, NULL, &si, &pi);

    if (!result)
    {
        cout << "Ошибка запуска сервера" << endl;

        CloseHandle(start);
        CloseHandle(run);
        CloseHandle(stop);

        return 1;
    }

    cout << "Игровой сервер запущен" << endl;

    bool started = false;

    while (WaitForSingleObject(pi.hProcess, 0) == WAIT_TIMEOUT)
    {
        cout << "1. Старт сражения" << endl;
        cout << "2. Пауза" << endl;
        cout << "3. Продолжение" << endl;
        cout << "4. Завершение сражения" << endl;
        cout << "Выберите команду: ";

        int command;
        cin >> command;

        if (command == 1)
        {
            if (!started)
            {
                SetEvent(start);
                started = true;

                cout << "Сражение началось" << endl;
            }
            else
            {
                cout << "Сражение уже началось" << endl;
            }
        }
        else if (command == 2)
        {
            if (started)
            {
                ResetEvent(run);
                cout << "Сражение приостановлено" << endl;
            }
            else
            {
                cout << "Запусти бой" << endl;
            }
        }
        else if (command == 3)
        {
            SetEvent(run);
            cout << "Сражение продолжается" << endl;
        }
        else if (command == 4)
        {
            SetEvent(stop);
            cout << "Сражение завершается" << endl;
            break;
        }
        else
        {
            cout << "Не понял приказа" << endl;
        }
    }

    SetEvent(stop);
    SetEvent(run);
    SetEvent(start);

    WaitForSingleObject(pi.hProcess, INFINITE);

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    CloseHandle(start);
    CloseHandle(run);
    CloseHandle(stop);

    cout << "Наступление завершено" << endl;

    return 0;
}

int main(int argc, char* argv[])
{
    setlocale(LC_ALL, "Russian");

    if (argc == 3 && string(argv[1]) == "--server")
    {
        int count = 0;

        for (int i = 0; argv[2][i] != '\0'; i++)
        {
            if (argv[2][i] < '0' || argv[2][i] > '9')
                return 1;

            count = count * 10 + argv[2][i] - '0';
        }

        if (count < 1 || count > 10) return 1;

        return Server(count);
    }

    return Controller();
}
