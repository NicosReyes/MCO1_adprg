/*
********************
Last names: Reyes, Ching
Language: C
Paradigm(s): Procedural
********************
*/

#include <stdio.h>
#include <string.h>

int mainMenu();
void registerAcc(char *accName);
void deposit(char *accName, double *currentBalance);
void withdraw(char *accName, double *currentBalance);
void currEx(double exchangeRates[]);
void recordCurrEx(double exchangeRates[]);
void showInterest(char *accName, double currentBalance);

typedef char string50[51];

int main(){
    string50 accName = "Dela Cruz, Juan";
    double currentBalance = 1000.00;
    
    // Default exchange rates relative to PHP base currency [PHP, USD, JPY, GBP, EUR, CNY]
    double exchangeRates[6] = {1.0, 52.0, 0.45, 65.0, 55.0, 7.5};

    while (1) {
        switch (mainMenu()) {
            case 1:
                registerAcc(accName);
                break;

            case 2:
                deposit(accName, &currentBalance);
                break;

            case 3:
                withdraw(accName, &currentBalance);
                break;

            case 4:
                currEx(exchangeRates);
                break;

            case 5:
                recordCurrEx(exchangeRates);
                break;

            case 6:
                showInterest(accName, currentBalance);
                break;

            default:
                printf("Invalid Choice!\n\n");
        }
    }
}

int mainMenu(){
    int choice;

    printf(
    "Select Transaction:\n"
    "[1] Register Account Name\n"
    "[2] Deposit Amount\n"
    "[3] Withdraw Amount\n"
    "[4] Currency Exchange\n"
    "[5] Record Exchange Rates\n"
    "[6] Show Interest Amount\n\n"
    );

    printf("Choice: ");
    scanf("%d", &choice);
    printf("\n\n***\nChoice: %d\n\n", choice);

    return choice;
}

void registerAcc(char *accName){
    printf(
        "Register Account Name\n\n"
        "Account Name: "
    );

    int c;
    while ((c = getchar()) != '\n' && c != EOF); // buffer clearing

    fgets(accName, sizeof(string50), stdin);
    accName[strcspn(accName, "\n")] = '\0'; // fgets cleaning
    
    printf("\n\n***\nAccount Name: %s\n\n", accName);
}

void deposit(char *accName, double *currentBalance){
    double depositAmount;

    printf(
        "Deposit Amount\n"
        "Account Name: %s\n"
        "Current Balance: %.2f\n"
        "Currency: PHP\n\n",
        accName,
        *currentBalance
    );

    printf("Deposit Amount: ");
    scanf("%lf", &depositAmount);
    
    *currentBalance += depositAmount;

    printf(
        "\n\n***\n"
        "Account Name: %s\n"
        "Deposit Amount: %.2f\n"
        "Updated Balance: %.2f\n\n", 
        accName,
        depositAmount,
        *currentBalance
    );
}

void withdraw(char *accName, double *currentBalance){
    double withdrawAmount;

    printf(
        "Withdraw Amount\n"
        "Account Name: %s\n"
        "Current Balance: %.2f\n"
        "Currency: PHP\n\n",
        accName,
        *currentBalance
    );

    printf("Withdraw Amount: ");
    scanf("%lf", &withdrawAmount);

    if (withdrawAmount <= *currentBalance) {
        *currentBalance -= withdrawAmount;
        printf(
            "\n\n***\n"
            "Account Name: %s\n"
            "Withdraw Amount: %.2f\n"
            "Updated Balance: %.2f\n\n", 
            accName,
            withdrawAmount,
            *currentBalance
        );
    } else {
        printf("\n\n***\nError: Insufficient funds!\n\n");
    }
}

void currEx(double exchangeRates[]){
    int sourceChoice, targetChoice;
    double sourceAmount;
    
    const char* currencyNames[6] = {
        "Philippine Peso (PHP)",
        "United States Dollar (USD)",
        "Japanese Yen (JPY)",
        "British Pound Sterling (GBP)",
        "Euro (EUR)",
        "Chinese Yuan Renminbi (CNY)"
    };

    printf("Foreign Currency Exchange\n");
    for(int i = 0; i < 6; i++) {
        printf("[%d] %s\n", i + 1, currencyNames[i]);
    }

    printf("Source Currency (1-6): ");
    scanf("%d", &sourceChoice);
    
    printf("Source Amount: ");
    scanf("%lf", &sourceAmount);

    printf("\nExchanged Currency Options:\n");
    for(int i = 0; i < 6; i++) {
        printf("[%d] %s\n", i + 1, currencyNames[i]);
    }
    printf("Exchange Currency (1-6): ");
    scanf("%d", &targetChoice);

    if (sourceChoice >= 1 && sourceChoice <= 6 && targetChoice >= 1 && targetChoice <= 6) {
        double amountInPHP = sourceAmount * exchangeRates[sourceChoice - 1];
        double exchangedAmount = amountInPHP / exchangeRates[targetChoice - 1];

        printf(
            "\n\n***\n"
            "Source Currency = %s\n"
            "Source Amount = %.2f\n"
            "Exchanged Currency = %s\n"
            "Exchange Amount = %.2f\n\n",
            currencyNames[sourceChoice - 1],
            sourceAmount,
            currencyNames[targetChoice - 1],
            exchangedAmount
        );
    } else {
        printf("\n\n***\nInvalid currency selection.\n\n");
    }
}

void recordCurrEx(double exchangeRates[]){
    int curr;
    double rate;

    printf(
        "Record Exchange Rate\n"
        "[1] Philippine Peso (PHP)\n"
        "[2] United States Dollar (USD)\n"
        "[3] Japanese Yen (JPY)\n"
        "[4] British Pound Sterling (GBP)\n"
        "[5] Euro (EUR)\n"
        "[6] Chinese Yuan Renminbi (CNY)\n\n"
    );

    printf("Select Foreign Currency: ");
    scanf("%d", &curr);
    printf("Exchange Rate: ");
    scanf("%lf", &rate);

    if (curr >= 1 && curr <= 6) {
        exchangeRates[curr - 1] = rate;
    }

    printf(
        "\n\n***\n"
        "Select Foreign Currency: %d\n"
        "Exchange Rate: %.2f\n\n", 
        curr,
        rate
    );
}

void showInterest(char *accName, double currentBalance){
    int days;
    double annualRate = 0.05;

    printf(
        "Show Interest Amount\n"
        "Account Name: %s\n"
        "Current Balance: %.2f\n"
        "Currency: PHP\n"
        "Interest Rate: 5%%\n\n",
        accName,
        currentBalance
    );

    printf("Total Number of Days: ");
    scanf("%d", &days);

    printf("\nDay\tInterest\tBalance\n");
    double runningBalance = currentBalance;
    
    for(int day = 1; day <= days; day++) {
        double dailyInterest = runningBalance * (annualRate / 365.0);
        runningBalance += dailyInterest;
        printf("%d\t%.2f\t\t%.2f\n", day, dailyInterest, runningBalance);
    }
    printf("\n\n");
}
