/*
********************
Last names: Reyes, Ching
Language: Kotlin
Paradigm(s): Object-Oriented / Procedural
********************
*/

import java.util.Scanner

class Main {
    private var accName: String = "Dela Cruz, Juan"
    private var currentBalance: Double = 1000.00
    private val accountCurrency: String = "PHP"
    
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
        while (true) {
            when (mainMenu()) {
                1 -> registerAcc()
                2 -> deposit()
                3 -> withdraw()
                4 -> currEx()
                5 -> recordCurrEx()
                6 -> showInterest()
                else -> println("Invalid Choice!\n")
            }
        }
    }

    private fun mainMenu(): Int {
        print(
            """
            Select Transaction:
            [1] Register Account Name
            [2] Deposit Amount
            [3] Withdraw Amount
            [4] Currency Exchange
            [5] Record Exchange Rates
            [6] Show Interest Amount
            
            Choice: 
            """.trimIndent()
        )

        val choice = scanner.nextInt()
        println("\n\n***\nChoice: $choice\n")

        return choice
    }

    private fun registerAcc() {
        print(
            """
            Register Account Name
            
            Account Name: 
            """.trimIndent()
        )

        scanner.nextLine() // Clear buffer before reading line
        accName = scanner.nextLine()

        println("\n\n***\nAccount Name: $accName\n")
    }

    private fun deposit() {
        println(
            """
            Deposit Amount
            Account Name: $accName
            Current Balance: ${"%.2f".format(currentBalance)}
            Currency: $accountCurrency
            
            """.trimIndent()
        )

        print("Deposit Amount: ")
        val depositAmount = scanner.nextDouble()
        currentBalance += depositAmount

        println(
            """
            
            ***
            Account Name: $accName
            Deposit Amount: ${"%.2f".format(depositAmount)}
            Updated Balance: ${"%.2f".format(currentBalance)}
            
            """.trimIndent()
        )
    }

    private fun withdraw() {
        println(
            """
            Withdraw Amount
            Account Name: $accName
            Current Balance: ${"%.2f".format(currentBalance)}
            Currency: $accountCurrency
            
            """.trimIndent()
        )

        print("Withdraw Amount: ")
        val withdrawAmount = scanner.nextDouble()
        
        if (withdrawAmount <= currentBalance) {
            currentBalance -= withdrawAmount
            println(
                """
                
                ***
                Account Name: $accName
                Withdraw Amount: ${"%.2f".format(withdrawAmount)}
                Updated Balance: ${"%.2f".format(currentBalance)}
                
                """.trimIndent()
            )
        } else {
            println("\n\n***\nError: Insufficient funds!\n")
        }
    }

    private fun currEx() {
        println("Foreign Currency Exchange")
        println("Source Currency Option:")
        for (i in currencyNames.indices) {
            println("[${i + 1}]${currencyNames[i]}")
        }
        
        print("Source Currency (1-6): ")
        val sourceChoice = scanner.nextInt()
        
        print("Source Amount: ")
        val sourceAmount = scanner.nextDouble()

        println("\nExchanged Currency Options:")
        for (i in currencyNames.indices) {
            println("[${i + 1}]${currencyNames[i]}")
        }
        
        print("Exchange Currency (1-6): ")
        val targetChoice = scanner.nextInt()

        if (sourceChoice in 1..6 && targetChoice in 1..6) {
            val amountInPHP = sourceAmount * exchangeRates[sourceChoice - 1]
            val exchangedAmount = amountInPHP / exchangeRates[targetChoice - 1]

            println(
                """
                
                ***
                Source Currency = ${currencyNames[sourceChoice - 1]}
                Source Amount = ${"%.2f".format(sourceAmount)}
                Exchanged Currency = ${currencyNames[targetChoice - 1]}
                Exchange Amount = ${"%.2f".format(exchangedAmount)}
                
                """.trimIndent()
            )
        } else {
            println("\n\n***\nInvalid currency selection.\n")
        }
    }

    private fun recordCurrEx() {
        println(
            """
            Record Exchange Rate
            [1] Philippine Peso (PHP)
            [2] United States Dollar (USD)
            [3] Japanese Yen (JPY)
            [4] British Pound Sterling (GBP)
            [5] Euro (EUR)
            [6] Chinese Yuan Renminbi (CNY)
            
            """.trimIndent()
        )

        print("Select Foreign Currency: ")
        val curr = scanner.nextInt()

        print("Exchange Rate: ")
        val rate = scanner.nextDouble()

        if (curr in 1..6) {
            exchangeRates[curr - 1] = rate
        }

        println(
            """
            
            ***
            Select Foreign Currency: $curr
            Exchange Rate: ${"%.2f".format(rate)}
            
            """.trimIndent()
        )
    }

    private fun showInterest() {
        println(
            """
            Show Interest Amount
            Account Name: $accName
            Current Balance: ${"%.2f".format(currentBalance)}
            Currency: $accountCurrency
            Interest Rate: 5%
            
            """.trimIndent()
        )

        print("Total Number of Days: ")
        val days = scanner.nextInt()

        println("\nDay\tInterest\tBalance")
        var runningBalance = currentBalance
        val annualRate = 0.05

        for (day in 1..days) {
            val dailyInterest = runningBalance * (annualRate / 365.0)
            runningBalance += dailyInterest
            println("$day\t${"\%.2f".format(dailyInterest)}\t\t${"%.2f".format(runningBalance)}")
        }
        println("\n")
    }
}

fun main() {
    val app = Main()
    app.start()
}
