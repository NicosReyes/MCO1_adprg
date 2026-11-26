/*
********************
Last names: Reyes, Ching
Group #: 2
Language: Kotlin
Paradigm(s): Object-Oriented / Procedural
********************
*/

import java.io.File
import java.io.RandomAccessFile
import java.math.BigDecimal
import java.math.RoundingMode
import java.time.LocalDate
import java.time.LocalDateTime
import java.time.LocalTime
import java.time.YearMonth
import java.time.format.DateTimeFormatter
import java.time.format.ResolverStyle
import java.time.temporal.ChronoUnit
import java.util.Scanner
import kotlin.system.exitProcess

// ===================================================================
// Constants
// ===================================================================
const val DEFAULT_CSV = "bank_transactions.csv"
const val CSV_HEADER = "account_name,account_number,date,time,currency,amount,type,current_balance"
const val ANNUAL_INTEREST_RATE = 0.05
const val MIN_INITIAL_DEPOSIT = 5000.00

val DATE_IN: DateTimeFormatter = DateTimeFormatter.ofPattern("d/M/uuuu").withResolverStyle(ResolverStyle.STRICT)
val TIME_IN: DateTimeFormatter = DateTimeFormatter.ofPattern("H:mm:ss").withResolverStyle(ResolverStyle.STRICT)
val DATE_OUT: DateTimeFormatter = DateTimeFormatter.ofPattern("dd/MM/uuuu")
val TIME_OUT: DateTimeFormatter = DateTimeFormatter.ofPattern("HH:mm:ss")

// ===================================================================
// Data model
// ===================================================================
class Account(val name: String, val number: Long, var balance: Double)

class Transaction(
    val rowNo: Int,
    val name: String,
    val number: Long,
    val date: LocalDate,
    val time: LocalTime,
    val type: String,          // "deposit" or "withdrawal"
    val amount: Double,
    var balance: Double        // var: may be imputed during cleaning
) {
    val dateTime: LocalDateTime get() = LocalDateTime.of(date, time)
    val isDeposit: Boolean get() = type == "deposit"
}

class IngestStats {
    var totalRows = 0
    var phpRows = 0
    var nonPhpRows = 0
    var errorRows = 0
    var imputedRows = 0
}

class IngestResult(val transactions: List<Transaction>, val stats: IngestStats, val errors: List<String>)

// ===================================================================
// Small helpers (formatting, CSV)
// ===================================================================
/** Plain 2-decimal text. Rounds the exact binary value half-even, which is what C's printf("%.2f") does. */
fun plain2(x: Double): String {
    val negative = x < 0.0 || (x == 0.0 && 1.0 / x < 0.0)
    val s = BigDecimal(Math.abs(x)).setScale(2, RoundingMode.HALF_EVEN).toPlainString()
    return if (negative) "-$s" else s
}

/** "1,234,567.89" style formatting (2 decimals). */
fun money(x: Double): String {
    val s = plain2(x)
    val neg = s.startsWith("-")
    val body = if (neg) s.substring(1) else s
    val dot = body.indexOf('.')
    val intPart = body.substring(0, dot)
    val sb = StringBuilder()
    if (neg) sb.append('-')
    for (i in intPart.indices) {
        if (i > 0 && (intPart.length - i) % 3 == 0) sb.append(',')
        sb.append(intPart[i])
    }
    sb.append(body.substring(dot))
    return sb.toString()
}

fun count(n: Int): String {
    val s = n.toString()
    val sb = StringBuilder()
    for (i in s.indices) {
        if (i > 0 && (s.length - i) % 3 == 0) sb.append(',')
        sb.append(s[i])
    }
    return sb.toString()
}

fun roundCents(x: Double): Double = Math.floor(x * 100.0 + 0.5) / 100.0

/** Quote a CSV field only when needed (comma-formatted numbers contain commas). */
fun csvField(s: String): String =
    if (s.contains(',') || s.contains('"') || s.contains('\n')) "\"" + s.replace("\"", "\"\"") + "\"" else s

fun splitCsvLine(line: String): List<String> {
    val out = ArrayList<String>()
    val sb = StringBuilder()
    var inQuotes = false
    var i = 0
    while (i < line.length) {
        val c = line[i]
        if (inQuotes) {
            if (c == '"') {
                if (i + 1 < line.length && line[i + 1] == '"') { sb.append('"'); i++ } else inQuotes = false
            } else sb.append(c)
        } else {
            when (c) {
                '"' -> inQuotes = true
                ',' -> { out.add(sb.toString()); sb.setLength(0) }
                else -> sb.append(c)
            }
        }
        i++
    }
    out.add(sb.toString())
    return out
}

fun writeCsv(path: String, header: List<String>, rows: List<List<String>>) {
    val sb = StringBuilder()
    sb.append(header.joinToString(",")).append('\n')
    for (r in rows) sb.append(r.joinToString(",") { csvField(it) }).append('\n')
    File(path).writeText(sb.toString())
}

fun printPreview(header: List<String>, rows: List<List<String>>, limit: Int = 2) {
    println(header.joinToString(" | "))
    if (rows.isEmpty()) println("(no rows)")
    for (r in rows.take(limit)) println(r.joinToString(" | "))
}

fun parseAmountText(s: String): Double? {
    val v = s.replace(",", "").trim().toDoubleOrNull()
    return if (v == null || v.isNaN() || v.isInfinite()) null else v
}

// ===================================================================
// Data ingestion (REQ-0003 .. REQ-0005)
// ===================================================================
object Ingestion {
    private val REQUIRED = listOf("account_name", "account_number", "date", "time", "currency", "amount", "type")

    /**
     * Reads the CSV, validates and cleans every row.
     *  - counts total rows and logs each unparseable / incomplete row
     *  - keeps PHP rows only (other currencies are excluded, not errors)
     *  - converts money to Double and dates/times to java.time types
     *  - a missing current_balance is imputed (previous balance +/- amount);
     *    any other incomplete row is filtered out
     */
    fun load(path: String): IngestResult {
        val stats = IngestStats()
        val errors = ArrayList<String>()
        val rows = ArrayList<Transaction>()
        val file = File(path)
        if (!file.exists()) return IngestResult(rows, stats, listOf("File not found: $path"))

        val lines = file.readLines()
        if (lines.isEmpty()) return IngestResult(rows, stats, listOf("File is empty: $path"))

        val header = splitCsvLine(lines[0].removePrefix("\uFEFF")).map { it.trim().lowercase() }
        val idx = HashMap<String, Int>()
        for ((i, h) in header.withIndex()) idx[h] = i
        val missingCols = REQUIRED.filter { !idx.containsKey(it) }
        if (missingCols.isNotEmpty()) return IngestResult(rows, stats, listOf("Missing column(s): $missingCols"))
        val balIdx: Int? = idx["current_balance"]   // optional column (can be imputed)

        val noBalance = HashSet<Transaction>()
        for (lineNo in 1 until lines.size) {
            val raw = lines[lineNo]
            if (raw.isBlank()) continue
            stats.totalRows++
            val f = splitCsvLine(raw).map { it.trim() }
            fun cell(col: String): String {
                val i = idx[col] ?: return ""
                return if (i < f.size) f[i] else ""
            }

            val missing = REQUIRED.firstOrNull { cell(it).isEmpty() }
            if (missing != null) { stats.errorRows++; errors.add("Line ${lineNo + 1}: missing $missing"); continue }

            val date = try { LocalDate.parse(cell("date"), DATE_IN) } catch (e: Exception) { null }
            if (date == null) { stats.errorRows++; errors.add("Line ${lineNo + 1}: invalid date '${cell("date")}'"); continue }
            val time = try { LocalTime.parse(cell("time"), TIME_IN) } catch (e: Exception) { null }
            if (time == null) { stats.errorRows++; errors.add("Line ${lineNo + 1}: invalid time '${cell("time")}'"); continue }

            val amount = parseAmountText(cell("amount"))
            if (amount == null || amount <= 0.0) {
                stats.errorRows++; errors.add("Line ${lineNo + 1}: invalid amount '${cell("amount")}'"); continue
            }
            val type = cell("type").lowercase()
            if (type != "deposit" && type != "withdrawal") {
                stats.errorRows++; errors.add("Line ${lineNo + 1}: invalid type '${cell("type")}'"); continue
            }
            val numText = cell("account_number")
            if (numText.length != 10 || !numText.all { it in '0'..'9' }) {
                stats.errorRows++; errors.add("Line ${lineNo + 1}: invalid account number '$numText'"); continue
            }

            // Currency filter (PHP only)
            if (cell("currency").uppercase() != "PHP") { stats.nonPhpRows++; continue }
            stats.phpRows++

            val balText = if (balIdx != null && balIdx < f.size) f[balIdx] else ""
            val bal = parseAmountText(balText)
            val tx = Transaction(lineNo + 1, cell("account_name"), numText.toLong(), date, time, type, amount, bal ?: 0.0)
            if (bal == null) noBalance.add(tx)
            rows.add(tx)
        }

        // Chronological order (file order breaks ties), then impute missing balances.
        val sorted = rows.sortedWith(compareBy<Transaction>({ it.dateTime }, { it.rowNo }))
        if (noBalance.isNotEmpty()) {
            val running = HashMap<Long, Double>()
            for (t in sorted) {
                if (noBalance.contains(t)) {
                    val prev = running[t.number] ?: 0.0
                    t.balance = if (t.isDeposit) prev + t.amount else prev - t.amount
                    stats.imputedRows++
                    errors.add("Line ${t.rowNo}: missing current_balance imputed as ${plain2(t.balance)}")
                }
                running[t.number] = t.balance
            }
        }
        return IngestResult(sorted, stats, errors)
    }
}

// ===================================================================
// Interest (shared by "Show Interest Amount" and Report 2)
// ===================================================================
fun projectInterest(balance: Double, days: Int): Double {
    var b = balance
    for (d in 1..days) b += b * (ANNUAL_INTEREST_RATE / 365.0)   // Daily Interest = EOD Balance x (Rate / 365)
    return b - balance
}

// ===================================================================
// Reports (REQ-0006 .. REQ-0010)
// ===================================================================
class ReportEngine(private val txs: List<Transaction>) {
    // accounts in order of first appearance; each list is chronological
    private val byAccount: Map<Long, List<Transaction>> = txs.groupBy { it.number }
    private val asOf: LocalDate = txs.last().date          // latest date in the (sorted) data
    private val lastMonth: YearMonth = YearMonth.from(asOf).minusMonths(1)
    private var totalInterest = 0.0

    private fun nameOf(list: List<Transaction>) = list.last().name

    /** EOD balance for every day of [month]; 0.0 before the first transaction. */
    private fun endOfDayBalances(list: List<Transaction>, month: YearMonth): DoubleArray {
        val result = DoubleArray(month.lengthOfMonth())
        var i = 0
        var bal = 0.0
        for (day in 1..month.lengthOfMonth()) {
            val d = month.atDay(day)
            while (i < list.size && !list[i].date.isAfter(d)) { bal = list[i].balance; i++ }
            result[day - 1] = bal
        }
        return result
    }

    fun generateAll() {
        println("Using data up to ${asOf.format(DATE_OUT)}; last month = ${lastMonth.month} ${lastMonth.year}\n")
        report1()
        report2()
        report3()
        report4()
        summary()
    }

    // ---- Report 1: Banking Privilege Tiers -----------------------------------
    private fun report1() {
        class Row(val name: String, val age: Long, val bal: Double, val adb: Double)
        val rows = ArrayList<Row>()
        for ((_, list) in byAccount) {
            var sum = 0.0
            for (b in endOfDayBalances(list, lastMonth)) sum += b
            val adb = sum / lastMonth.lengthOfMonth()
            if (adb >= 100000.00) {
                val age = ChronoUnit.DAYS.between(list.first().date, asOf)
                rows.add(Row(nameOf(list), age, list.last().balance, adb))
            }
        }
        val sorted = rows.sortedWith(compareByDescending<Row> { it.adb }.thenBy { it.name })
        val header = listOf("AccountName", "AccountAge", "CurrentBalance", "AverageDailyBalance", "PrivilegeTier")
        val table = sorted.map {
            val tier = if (it.adb < 500000.00) "Silver" else if (it.adb < 1000000.00) "Gold" else "Platinum"
            listOf(it.name, it.age.toString(), money(it.bal), money(it.adb), tier)
        }
        writeCsv("report1_banking_privilege_tiers.csv", header, table)
        println("Report 1: Banking Privilege Tiers")
        printPreview(header, table)
        println("(Full table exported to report1_banking_privilege_tiers.csv)\n")
    }

    // ---- Report 2: Interest Expense Projection -------------------------------
    private fun report2() {
        class Row(val name: String, val bal: Double, val interest: Double)
        val rows = ArrayList<Row>()
        for ((_, list) in byAccount) {
            val bal = list.last().balance
            if (bal >= 10000.00) rows.add(Row(nameOf(list), bal, projectInterest(bal, 30)))
        }
        val sorted = rows.sortedWith(compareByDescending<Row> { it.interest }.thenBy { it.name })
        totalInterest = 0.0
        for (r in sorted) totalInterest += r.interest
        val header = listOf("AccountName", "CurrentBalance", "ExpectedInterest")
        val table = sorted.map { listOf(it.name, money(it.bal), money(it.interest)) }
        writeCsv("report2_interest_expense_projection.csv", header, table)
        println("Report 2: Interest Expense Projection")
        printPreview(header, table)
        println("(Full table exported to report2_interest_expense_projection.csv)\n")
    }

    // ---- Report 3: Suspicious Client Behavior --------------------------------
    private fun report3() {
        class Row(
            val name: String, val date: LocalDate, val withdrawn: Double,
            val depositCount: Int, val deposited: Double
        ) {
            val velocity: Double? = if (deposited > 0.0) withdrawn / deposited * 100.0 else null
            val suspicious: Boolean = withdrawn >= 500000.00 || (velocity != null && velocity >= 90.0)
        }
        val rows = ArrayList<Row>()
        for ((_, list) in byAccount) {
            for ((date, day) in list.groupBy { it.date }) {
                var withdrawn = 0.0
                var deposited = 0.0
                var depCount = 0
                for (t in day) {
                    if (t.isDeposit) { depCount++; deposited += t.amount } else withdrawn += t.amount
                }
                rows.add(Row(nameOf(list), date, withdrawn, depCount, deposited))
            }
        }
        // ascending Date, then Suspicious before Normal (descending RiskFlagLevel), then name
        val sorted = rows.sortedWith(
            compareBy<Row> { it.date }.thenByDescending { it.suspicious }.thenBy { it.name }
        )
        val header = listOf(
            "AccountName", "Date", "TotalWithdrawalAmounts", "NumberOfDeposits",
            "TotalDepositAmounts", "TurnoverVelocity(%)", "RiskFlagLevel"
        )
        val table = sorted.map {
            val v = it.velocity
            listOf(
                it.name, it.date.format(DATE_OUT), money(it.withdrawn), it.depositCount.toString(),
                money(it.deposited), if (v != null) money(v) else "N/A",
                if (it.suspicious) "Suspicious" else "Normal"
            )
        }
        writeCsv("report3_suspicious_client_behavior.csv", header, table)
        println("Report 3: Suspicious Client Behavior")
        printPreview(header, table)
        println("(Full table exported to report3_suspicious_client_behavior.csv)\n")
    }

    // ---- Report 4 (custom): Monthly Net Cash Flow Watchlist ------------------
    /*
     * JUSTIFICATION: A bank's liquidity depends on deposits staying in the bank. Reports 1-3
     * look at balances, interest cost and single-day risk, but none shows which clients are
     * steadily draining their accounts. This report summarises LAST MONTH per client
     * (deposits, withdrawals, net cash flow) and sorts by net cash flow ascending, so the
     * clients with the largest net OUTFLOW come first. Relationship managers can contact
     * them early (retention) and treasury can forecast funding needs.
     */
    private fun report4() {
        class Row(val name: String, val n: Int, val dep: Double, val wd: Double, val bal: Double) {
            val net: Double = dep - wd
        }
        val rows = ArrayList<Row>()
        for ((_, list) in byAccount) {
            var n = 0
            var dep = 0.0
            var wd = 0.0
            for (t in list) {
                if (YearMonth.from(t.date) == lastMonth) {
                    n++
                    if (t.isDeposit) dep += t.amount else wd += t.amount
                }
            }
            rows.add(Row(nameOf(list), n, dep, wd, list.last().balance))
        }
        val sorted = rows.sortedWith(compareBy<Row> { it.net }.thenBy { it.name })
        val header = listOf(
            "AccountName", "TransactionCount", "TotalDeposits", "TotalWithdrawals",
            "NetCashFlow", "CurrentBalance", "FlowStatus"
        )
        val table = sorted.map {
            listOf(
                it.name, it.n.toString(), money(it.dep), money(it.wd), money(it.net), money(it.bal),
                if (it.net < 0) "Net Outflow" else "Net Inflow"
            )
        }
        writeCsv("report4_net_cash_flow_watchlist.csv", header, table)
        println("Report 4: Monthly Net Cash Flow Watchlist (custom)")
        printPreview(header, table)
        println("(Full table exported to report4_net_cash_flow_watchlist.csv)\n")
    }

    // ---- summary.json ---------------------------------------------------------
    private fun summary() {
        var totalDeposits = 0.0
        var totalWithdrawals = 0.0
        for (t in txs) { if (t.isDeposit) totalDeposits += t.amount else totalWithdrawals += t.amount }
        var totalBalance = 0.0
        for (list in byAccount.values) totalBalance += list.last().balance
        val json = "{\n" +
                "  \"total_accounts\": ${byAccount.size},\n" +
                "  \"total_deposits\": ${plain2(totalDeposits)},\n" +
                "  \"total_withdrawals\": ${plain2(totalWithdrawals)},\n" +
                "  \"total_balance\": ${plain2(totalBalance)},\n" +
                "  \"total_interest_expense\": ${plain2(totalInterest)}\n" +
                "}\n"
        File("summary.json").writeText(json)
        println("Summary State (summary.json):")
        print(json)
        println()
    }
}

// ===================================================================
// Application (menu + banking transactions), structured like MCO1's Main
// ===================================================================
class Main(private val csvPath: String) {
    private val accounts = ArrayList<Account>()
    private var dataset: List<Transaction>? = null

    // Exchange rates relative to PHP base currency (PHP, USD, JPY, GBP, EUR, CNY)
    private val exchangeRates = doubleArrayOf(1.0, 52.0, 0.45, 65.0, 55.0, 7.5)
    private val currencyNames = arrayOf(
        "Philippine Peso (PHP)",
        "United States Dollar (USD)",
        "Japanese Yen (JPY)",
        "British Pound Sterling (GBP)",
        "Euro (EUR)",
        "Chinese Yuan Renminbi (CNY)"
    )

    private val scanner = Scanner(System.`in`)

    fun start() {
        loadAccountsFromFile()
        while (true) {
            when (mainMenu()) {
                1 -> registerAcc()
                2 -> deposit()
                3 -> withdraw()
                4 -> currEx()
                5 -> recordCurrEx()
                6 -> showInterest()
                7 -> generateReports()
                0 -> { println("Goodbye!"); return }
                else -> println("Invalid Choice!\n")
            }
        }
    }

    // ---- input helpers (line based, so bad input never crashes the program) ----
    private fun prompt(msg: String): String {
        print(msg)
        System.out.flush()
        if (!scanner.hasNextLine()) { println(); exitProcess(0) }   // EOF -> quit cleanly
        return scanner.nextLine().trim()
    }

    private fun promptInt(msg: String): Int? = prompt(msg).toIntOrNull()

    private fun promptAmount(msg: String): Double? = parseAmountText(prompt(msg))

    private fun askYesNo(msg: String): Boolean {
        while (true) {
            val a = prompt(msg).uppercase()
            if (a == "Y") return true
            if (a == "N") return false
            println("Please enter Y or N.")
        }
    }

    private fun mainMenu(): Int {
        println(
            """
            Select Transaction:
            [1] Register Account
            [2] Deposit Amount
            [3] Withdraw Amount
            [4] Currency Exchange
            [5] Record Exchange Rates
            [6] Show Interest Amount
            [7] Generate Reports
            [0] Exit
            """.trimIndent()
        )
        val choice = promptInt("\nChoice: ") ?: -1
        println("\n***\nChoice: $choice\n")
        return choice
    }

    // ---- account storage (REQ-0001, REQ-0002) ---------------------------------
    /** Rebuilds accounts (latest balance per account) from the CSV so work persists between runs. */
    private fun loadAccountsFromFile() {
        accounts.clear()
        val result = Ingestion.load(csvPath)
        for (t in result.transactions) {           // already chronological
            val acc = accounts.firstOrNull { it.number == t.number }
            if (acc == null) accounts.add(Account(t.name, t.number, t.balance))
            else acc.balance = t.balance
        }
    }

    private fun findAccount(input: String): Account? {
        val q = input.trim()
        return accounts.firstOrNull { it.name.equals(q, ignoreCase = true) || it.number.toString() == q }
    }

    private fun askAccount(): Account? {
        val acc = findAccount(prompt("Account Name (or Account Number): "))
        if (acc == null) println("\nError: Account not found.\n")
        return acc
    }

    /** REQ-0002: append one transaction row to the CSV. */
    private fun saveTransaction(acc: Account, type: String, amount: Double) {
        val now = LocalDateTime.now()
        val file = File(csvPath)
        try {
            if (!file.exists() || file.length() == 0L) {
                file.writeText(CSV_HEADER + "\r\n")
            } else {
                // make sure the last existing line is terminated before appending
                RandomAccessFile(file, "r").use { raf ->
                    raf.seek(file.length() - 1)
                    if (raf.read() != '\n'.code) file.appendText("\r\n")
                }
            }
            val row = listOf(
                acc.name, acc.number.toString(), now.format(DATE_OUT), now.format(TIME_OUT),
                "PHP", plain2(amount), type, plain2(acc.balance)
            ).joinToString(",") { csvField(it) }
            file.appendText(row + "\r\n")
        } catch (e: Exception) {
            println("Warning: could not write to $csvPath (${e.message})")
        }
    }

    // ---- [1] Register ---------------------------------------------------------
    private fun isValidName(n: String): Boolean =
        n.split(" ").size >= 2 && Regex("^[\\p{L}][\\p{L} .'\\-]*$").matches(n)

    private fun registerAcc() {
        do {
            println("Register Account")
            val name = prompt("Account Name (First name Last name): ").replace(Regex("\\s+"), " ")
            if (!isValidName(name) || name.length > 50) {
                println("\nError: Enter a first name and a last name (letters only, no commas).\n")
                continue
            }
            if (findAccount(name) != null) {
                println("\nError: An account with that name already exists.\n")
                continue
            }
            val initial = promptAmount("Initial Deposit: ")
            if (initial == null || initial < MIN_INITIAL_DEPOSIT) {
                println("\nError: Initial deposit must be at least Php ${money(MIN_INITIAL_DEPOSIT)}.\n")
                continue
            }
            // next number after the highest existing account number (10 digits)
            var next = 1092000000L
            for (a in accounts) if (a.number > next) next = a.number
            next++
            val acc = Account(name, next, roundCents(initial))
            accounts.add(acc)
            saveTransaction(acc, "deposit", acc.balance)
            println("\n***\nAccount Number: $next\nAccount created successfully!\n")
        } while (askYesNo("Register another account? (Y/N): "))
        println()
    }

    // ---- [2] Deposit ----------------------------------------------------------
    private fun deposit() {
        do {
            println("Deposit Amount")
            val acc = askAccount() ?: continue
            println("Account Name: ${acc.name}")
            println("Current Balance: ${plain2(acc.balance)}")
            println("Currency: PHP")
            val amt = promptAmount("Deposit Amount: ")
            if (amt == null || amt <= 0.0) { println("\nError: Invalid amount.\n"); continue }
            val rounded = roundCents(amt)
            acc.balance = roundCents(acc.balance + rounded)
            saveTransaction(acc, "deposit", rounded)
            println("Updated Balance: ${plain2(acc.balance)}\n")
        } while (askYesNo("Deposit another amount? (Y/N): "))
        println()
    }

    // ---- [3] Withdraw ---------------------------------------------------------
    private fun withdraw() {
        do {
            println("Withdraw Amount")
            val acc = askAccount() ?: continue
            println("Account Name: ${acc.name}")
            println("Current Balance: ${plain2(acc.balance)}")
            println("Currency: PHP")
            val amt = promptAmount("Withdraw Amount: ")
            if (amt == null || amt <= 0.0) { println("\nError: Invalid amount.\n"); continue }
            val rounded = roundCents(amt)
            if (rounded > acc.balance) { println("\n***\nError: Insufficient funds!\n"); continue }
            acc.balance = roundCents(acc.balance - rounded)
            saveTransaction(acc, "withdrawal", rounded)
            println("Updated Balance: ${plain2(acc.balance)}\n")
        } while (askYesNo("Withdraw another amount? (Y/N): "))
        println()
    }

    // ---- [4] Currency exchange (from MCO1) ------------------------------------
    private fun currEx() {
        println("Foreign Currency Exchange")
        println("Source Currency Option:")
        for (i in currencyNames.indices) println("[${i + 1}] ${currencyNames[i]}")
        val src = promptInt("Source Currency (1-6): ") ?: 0
        val amount = promptAmount("Source Amount: ")

        println("\nExchanged Currency Options:")
        for (i in currencyNames.indices) println("[${i + 1}] ${currencyNames[i]}")
        val dst = promptInt("Exchange Currency (1-6): ") ?: 0

        if (src in 1..6 && dst in 1..6 && amount != null && amount >= 0.0) {
            val inPhp = amount * exchangeRates[src - 1]
            val exchanged = inPhp / exchangeRates[dst - 1]
            println(
                "\n***\n" +
                        "Source Currency = ${currencyNames[src - 1]}\n" +
                        "Source Amount = ${plain2(amount)}\n" +
                        "Exchanged Currency = ${currencyNames[dst - 1]}\n" +
                        "Exchange Amount = ${plain2(exchanged)}\n"
            )
        } else {
            println("\n***\nInvalid currency selection.\n")
        }
    }

    // ---- [5] Record exchange rates (from MCO1) --------------------------------
    private fun recordCurrEx() {
        println("Record Exchange Rate")
        for (i in currencyNames.indices) println("[${i + 1}] ${currencyNames[i]}")
        println()
        val cur = promptInt("Select Foreign Currency: ") ?: 0
        val rate = promptAmount("Exchange Rate: ")
        if (cur in 1..6 && rate != null && rate > 0.0) {
            exchangeRates[cur - 1] = rate
            println("\n***\nSelect Foreign Currency: $cur\nExchange Rate: ${plain2(rate)}\n")
        } else {
            println("\n***\nInvalid input. Rate not recorded.\n")
        }
    }

    // ---- [6] Show interest (from MCO1, now per account) -----------------------
    private fun showInterest() {
        println("Show Interest Amount")
        val acc = askAccount() ?: return
        println("Account Name: ${acc.name}")
        println("Current Balance: ${plain2(acc.balance)}")
        println("Currency: PHP")
        println("Interest Rate: 5%")
        val days = promptInt("Total Number of Days: ")
        if (days == null || days < 1) { println("\nError: Invalid number of days.\n"); return }

        println("\nDay\tInterest\tBalance")
        var running = acc.balance
        for (day in 1..days) {
            val daily = running * (ANNUAL_INTEREST_RATE / 365.0)
            running += daily
            println("$day\t${plain2(daily)}\t\t${plain2(running)}")
        }
        println("\n")
    }

    // ---- [7] Generate reports -------------------------------------------------
    private fun generateReports() {
        while (true) {
            println("Generate Reports")
            println("[1] Load the file")
            println("[2] Generate Reports")
            println("[0] Back")
            when (promptInt("Enter choice: ")) {
                1 -> loadFile()
                2 -> {
                    val data = dataset
                    if (data == null || data.isEmpty()) println("\nPlease load the file first (option 1).\n")
                    else {
                        println("\nGenerating reports...")
                        println("Outputs saved to individual files...\n")
                        ReportEngine(data).generateAll()
                    }
                }
                0 -> { println(); return }
                else -> println("\nInvalid Choice!\n")
            }
        }
    }

    private fun loadFile() {
        println("\nProcessing dataset...")
        val result = Ingestion.load(csvPath)
        val s = result.stats
        if (s.totalRows == 0) {
            println("Unable to load data: ${result.errors.firstOrNull() ?: "no rows found"}\n")
            return
        }
        println("(${count(s.totalRows)} rows loaded, ${count(s.phpRows)} filtered for PHP currency)")
        println(
            "Excluded non-PHP rows: ${count(s.nonPhpRows)} | Rows with errors removed: ${count(s.errorRows)} | " +
                    "Balances imputed: ${count(s.imputedRows)}"
        )
        if (result.errors.isNotEmpty()) {
            File("validation_log.txt").writeText(result.errors.joinToString("\n") + "\n")
            println("Details written to validation_log.txt")
        }
        println()
        dataset = result.transactions
    }
}

fun main(args: Array<String>) {
    val path = if (args.isNotEmpty()) args[0] else DEFAULT_CSV
    Main(path).start()
}
