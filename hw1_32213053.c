#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define MAX_LINE_LENGTH 256 // 입력받는 명령어는 최대 100줄로 제한
#define MAX_REGISTER_LENGTH 10 // 레지스터는 R0부터 R9까지 총 10개로 제한
#define MAX_INST_LENGTH 20 // 명령어는 최대 20자 이내로 작성됨


// 메모리 및 레지스터 선언

// 명령어 레지스터 Instruction Register 선언
typedef struct {
	char op[4];
	int operand1;
	int operand2;
	// 피연산자가 레지스터인지 정수인지 판단하기 위한 flag | 레지스터 형식이 0, 상수 형식이 1을 의미
	int isOp1;
	int isOp2;
	// 유효한 명령어인지에 대한 flag
	int valid;
} inst_reg;

// input.txt의 명령어를 가져올 공간인 Memory 구조체 배열
typedef struct {
	char op[4];
	int operand1;
	int operand2;
	// 피연산자가 레지스터인지 정수인지 판단하기 위한 flag | 레지스터 형식이 0, 상수 형식이 1을 의미
	int isOp1;
	int isOp2;
	// 유효한 명령어인지에 대한 flag
	int valid;
} memory;
memory Memory[MAX_LINE_LENGTH]; 

// 입력받은 후 전처리 과정에서 임시로 필요한 메모리 구조체 배열
typedef struct {
	char op[4];
	char operand1[10];
	char operand2[10];
	// 유효한 명령어인지에 대한 flag
	int valid;
}temp_Memory;
temp_Memory tempMemory[MAX_LINE_LENGTH];

// 프로세서 관련 변수 선언
int R[MAX_REGISTER_LENGTH] = { 0 }; // 연산 값을 저장하는 레지스터
// 실행할 명령어의 인덱스 (0부터 시작) = 실행할 명령어가 저장된 메모리의 주소 값 = (Instruction Pointer)
// 이 프로그램에서는 메모리 주소값을 0 ~ N으로 표현함
int pc = 0; 
int inst_cnt = 0; // 실제 읽어들인 명령어 줄 개수



// 명령어 입력/저장/관리/실행 관련 함수 선언
void process_input_file(const char *fileName);
void isValid(temp_Memory *temp_mem);
void preProcess();
void execute_instruction(inst_reg* inst, temp_Memory temp);
void init_reg();

// 명령어 연산 함수 선언 (add, sub, mul, div)
void add(inst_reg inst, temp_Memory temp);
void sub(inst_reg inst, temp_Memory temp);
void mul(inst_reg inst, temp_Memory temp);
void divi(inst_reg inst, temp_Memory temp);

void movi(inst_reg inst, temp_Memory temp);
void mov(inst_reg inst, temp_Memory temp);
void compare(inst_reg inst, temp_Memory temp);
void jump(inst_reg inst, temp_Memory temp);
void beq(inst_reg inst, temp_Memory temp);
void bne(inst_reg inst, temp_Memory temp);
void halt(inst_reg inst, temp_Memory temp);



int main() {
	// 명령어 read -> 임시 메모리에 명령어 저장
	process_input_file("input_gcd.txt");

	// 전처리 후 메모리에 명령어 저장
	preProcess();

	for (int i = 0; i < inst_cnt; i++) {
		printf("Memory[%d] :\toperator:%s\toperand1:%s\toperand2:%s\n", i, tempMemory[i].op, tempMemory[i].operand1, tempMemory[i].operand2);
	}
	printf("\n");

	init_reg();
	printf("total instructions are %d\n\n", inst_cnt);

	int i = 0;
	while (pc < inst_cnt) {
		int previous_pc = pc; // 실행 전 pc 값을 임시로 저장

		inst_reg* inst_reg_ = (inst_reg*)&Memory[pc];
		
		// pc 인덱스에 해당하는 명령어 레지스터에 저장된 명령어 실행(decode & execute)
		printf("[%d] ", pc);

		execute_instruction(inst_reg_, tempMemory[pc]);

		for (int j = 0; j < MAX_REGISTER_LENGTH; j++) {
			printf("R[%d]:%d ", j, R[j]); // 레지스터에 저장된 값 현황
		}

		printf("\nCurrent pc value(index) : %d\n\n", pc); // 현재 pc 값 표시
		
		// pc가 명령어에 의해 변경되지 않았으면(예를 들어 jump 명령어) pc를 1 증가시켜 다음 명령어로 진행
		// pc 값을 변경하는 명령어는 Jump, BEQ, BNE
		if (pc == previous_pc) {
			pc++;
		}
		i++;
	}

	printf("<<<<The pc value reached the end of the program.>>>>\n\n");
	printf("*******[Program ended.]*******");
	return 0;
}


void process_input_file(const char* fileName) {
	FILE* fp;
	char line[256]; // 명령어를 inst_reg에 저장하기 전에 한 줄씩 임시로 저장할 배열 정의

	// fopen()을 사용해 입력 파일 읽기
	fp = fopen(fileName, "r");

	if (fp == NULL) { // * 예외처리) 파일 읽기에 실패하면 오류메시지 출력 후 프로그램 종료
		printf("에러 발생 (파일을 열 수 없음)");
		exit(1);
	}

	printf("*******Success File read*******\n\n");

	// input.txt 파일의 끝에 도달할 때까지 한 줄씩 읽기
	while (fgets(line, sizeof(line), fp)) {
		if (inst_cnt >= MAX_LINE_LENGTH) {
			printf("Error : 명령어 개수가 최대치를 초과함");
			break;
		}

		// 줄바꿈 문자 제거
		size_t len = strlen(line);
		if (len > 0 && line[len - 1] == '\n') {
			line[len - 1] = '\0';
		}

		// 입력된 명령어를 임시 명령어 레지스터에 복사
		char* token = strtok(line, " ");
		if (!token) {
			tempMemory->valid = 0; // 예외처리) 빈줄이면 유효하지 않은 명령어
			continue;
		}
		if (token) strcpy(tempMemory[inst_cnt].op, token);

		// 입력된 피연산자1을 임시 명령어 레지스터에 복사
		token = strtok(NULL, " "); // 연속으로 토큰화 하기 위해서는 인자에 NULL 부여
		if (token) strcpy(tempMemory[inst_cnt].operand1, token);
		else strcpy(tempMemory[inst_cnt].operand1, "");

		// 입력된 피연산자2를 임시 명령어 레지스터에 복사
		token = strtok(NULL, " "); 
		if (token) strcpy(tempMemory[inst_cnt].operand2, token);
		else strcpy(tempMemory[inst_cnt].operand2, "");

		inst_cnt++; // 명령어 개수 count
	}

	// 예외처리) 명령어 개수가 최대치를 넘어가면 그대로 프로그램 종료
	if (inst_cnt > MAX_LINE_LENGTH) {
		printf("instruction count out of maximum\n");
		return 0;
	}

	fclose(fp);
}


// 모든 레지스터를 0으로 초기화
void init_reg() {
	for (int i = 0; i < MAX_REGISTER_LENGTH; i++) {
		R[i] = 0; 
	}
	printf("All register value is initialized.\n\n");
}


void isValid(temp_Memory* temp_mem) {
	// 유효성 검사 -> 유효하다면 1 아니면 0 레이블 부여 ( 예외처리 )

	const char* valid_operator[] = { "+", "-", "*", "/", "M", "H", "C", "J", "BEQ", "BNE" };
	const char* valid_operand_prefix[] = { "R", "0x" };

	// 유효성을 0으로 초기화 후 유효하다고 판단되면 유효성 부여
	temp_mem->valid = 0;

	// 0) 명령어가 유효한 명령어에 속하는지
	for (int i = 0; i < sizeof(valid_operator) / sizeof(valid_operator[0]); i++) {
		if (strcmp(temp_mem->op, valid_operator[i]) == 0) {
			temp_mem->valid = 1;
			break;
		}
	}

	// 1) +, -, *, / 명령어 유효성 검사
	if (strcmp(temp_mem->op, "+") == 0 || strcmp(temp_mem->op, "-") == 0 || strcmp(temp_mem->op, "*") == 0 || strcmp(temp_mem->op, "/") == 0) {
		char* token = strtok(temp_mem->operand1, " ");
		// 사칙연산 명령어의 피연산자1은 레지스터 혹은 Immidiate 형식이어야 함
		if (token && ((strncmp(token, valid_operand_prefix[0], 1) == 0) || (strncmp(token, valid_operand_prefix[1], 2) == 0))) {
			temp_mem->valid = 1;
		}

		// 사칙연산 명령어의 피연산자2는 레지스터 혹은 Immidiate 형식이어야 함
		token = strtok(temp_mem->operand2, " ");
		if (token && ((strncmp(token, valid_operand_prefix[0], 1) == 0) || (strncmp(token, valid_operand_prefix[1], 2) == 0))) {
			temp_mem->valid = 1;
		}

		// div 명령어에서 operand2가 0이면 x
		if (strcmp(temp_mem->op, "/") == 0) {
			if (strcmp(temp_mem->operand2, "0x0") != 0) {
				temp_mem->valid = 1;
			}
		}
	}

	// 2) Move, Move immidiate 명령어 유효성 검사
	else if (strcmp(temp_mem->op, "M") == 0) {
		char* token = strtok(temp_mem->operand1, " ");
		// M 명령어의 피연산자1은 반드시 레지스터 형식이어야 함
		if (strncmp(token, valid_operand_prefix[0], 1) == 0) {
			temp_mem->valid = 1;
		}

		// M 명령어의 피연산자2은 레지스터 혹은 Immidiate 형식이어야 함
		token = strtok(temp_mem->operand2, " ");
		if (strncmp(token, valid_operand_prefix[0], 1) == 0 || strncmp(token, valid_operand_prefix[1], 2) == 0) {
			temp_mem->valid = 1;
		}
	}

	// 3) H 명령어 유효성 검사
	else if (strcmp(temp_mem->op, "H") == 0) {
		char* token = strtok(temp_mem->operand1, " ");
		// H 명령어의 피연산자1은 존재하면 안됨
		if (temp_mem->operand1 == NULL) {
			// 동시에 H 명령어의 피연산자2는 존재하면 안됨
			token = strtok(temp_mem->operand2, " ");
			if (temp_mem->operand2 == NULL) {
				temp_mem->valid = 1;
			}
		}
	}

	// 4) Jump 명령어 유효성 검사
	else if (strcmp(temp_mem->op, "J") == 0) {
		char* token = strtok(temp_mem->operand1, " ");
		// J 명령어의 피연산자1은 레지스터 혹은 Immidiate 형식이어야 함
		if (token && ((strncmp(token, valid_operand_prefix[0], 1) == 0) || (strncmp(token, valid_operand_prefix[1], 2) == 0))) {
			temp_mem->valid = 1;
		}

		// J 명령어의 피연산자2는 존재하면 안됨
		token = strtok(temp_mem->operand2, " ");
		if (temp_mem->operand2 == NULL) {
			temp_mem->valid = 1;
		}

		// J 명령어의 피연산자1은 총 명령어 개수(할당된 메모리 크기) 안쪽이어야 함
		if (atoi(temp_mem->operand1) <= inst_cnt) {
			temp_mem->valid = 1;
		}
	}

	// 5) BEQ/BNE 명령어 유효성 검사
	else if (strcmp(temp_mem->op, "BEQ") == 0 || strcmp(temp_mem->op, "BNE") == 0) {
		char* token = strtok(temp_mem->operand1, " ");
		// BEQ/BNE 명령어의 피연산자1은 레지스터 혹은 Immidiate 형식이어야 함
		if (strncmp(token, valid_operand_prefix[0], 1) == 0 || strncmp(token, valid_operand_prefix[1], 2) == 0) {
			temp_mem->valid = 1;
		}

		// BEQ/BNE 명령어의 피연산자2는 존재하면 안됨
		token = strtok(temp_mem->operand2, " ");
		if (temp_mem->operand2 == NULL) {
			temp_mem->valid = 1;
		}

		// BEQ/BNE 명령어의 피연산자1은 총 명령어 개수(할당된 메모리 크기) 안쪽이어야 함
		if (atoi(temp_mem->operand1) <= inst_cnt) {
			temp_mem->valid = 1;
		}
	}

	// 레지스터 형식인 피연산자1의 값이 음수거나 10 이상일 때
	else if (strncmp(temp_mem->operand1, "R", 1) == 0) {
		int reg_num = atoi(&temp_mem->operand1[1]);
		if (reg_num >= 0 && reg_num <= MAX_REGISTER_LENGTH) {
			temp_mem->valid = 1;
		}
	}

	// 레지스터 형식인 피연산자2의 값이 음수거나 10이상일 때
	else if (strncmp(temp_mem->operand2, "R", 1) == 0) {
		int reg_num = atoi(&temp_mem->operand2[1]);
		if (reg_num >= 0 && reg_num <= MAX_REGISTER_LENGTH) {
			temp_mem->valid = 1;
		}
	}

	return;
}


// 전처리 실행 함수
void preProcess() {
	for (int i = 0; i < inst_cnt; i++) {
		// 유효성 부여
		isValid(&tempMemory[i]);

		// tempMemory의 명령어(연산자)를 명령어 레지스터에 저장
		strcpy(Memory[i].op, tempMemory[i].op);

		// tempMemory의 피연산자1 전처리 및 명령어 레지스터에 저장
		if (tempMemory[i].operand1 != NULL) {
			if (strncmp(tempMemory[i].operand1, "R", 1) == 0) {
				Memory[i].operand1 = atoi(&tempMemory[i].operand1[1]);
				if (Memory[i].operand1 >= MAX_REGISTER_LENGTH) {
					Memory[i].valid = 0;
				}
				Memory[i].isOp1 = 0; // 레지스터 형태
			}
			else if (strncmp(tempMemory[i].operand1, "0x", 2) == 0) {
				Memory[i].operand1 = (int)strtol(tempMemory[i].operand1 + 2, NULL, 16);
				Memory[i].isOp1 = 1; // 16진수 형태
			}
		}

		// tempMemory의 피연산자2 전처리 및 명령어 레지스터에 저장
		if (tempMemory[i].operand2 != NULL) {
			if (strncmp(tempMemory[i].operand2, "R", 1) == 0) {
				Memory[i].operand2 = atoi(&tempMemory[i].operand2[1]);
				if (Memory[i].operand2 >= MAX_REGISTER_LENGTH) {
					Memory[i].valid = 0;
				}
				Memory[i].isOp2 = 0;
			}
			else if (strncmp(tempMemory[i].operand2, "0x", 2) == 0) {
				Memory[i].operand2 = (int)strtol(tempMemory[i].operand2 + 2, NULL, 16);
				Memory[i].isOp2 = 1;
			}
		}
		// 명령어 유효성 복사
		Memory[i].valid = tempMemory[i].valid;
	}
}


void execute_instruction(inst_reg* inst, temp_Memory temp) {

	if (strcmp(inst->op, "+") == 0) {
		if (inst->valid == 0) {
			printf("Invalid Instruction.\n\n");
			return;
		}
		add(*inst, temp);
		return;
	}

	else if (strcmp(inst->op, "-") == 0) {
		if (inst->valid == 0) {
			printf("Invalid Instruction.\n");
			return;
		}
		sub(*inst, temp);
		return;
	}
		
	else if (strcmp(inst->op, "*") == 0) {
		if (inst->valid == 0) {
			printf("Invalid Instruction.\n");
			return;
		}
		mul(*inst, temp);
		return;
	}

	else if (strcmp(inst->op, "/") == 0) {
		if (inst->valid == 0) {
			printf("Invalid Instruction.\n");
			return;
		}
		divi(*inst, temp);
		return;
	}

	else if (strcmp(inst->op, "M") == 0) {
		if (inst->valid == 0) {
			printf("Invalid Instruction.\n");
			return;
		}
		if (inst->isOp2 == 0) {
			mov(*inst, temp);
		}
		else {
			movi(*inst, temp);
		}
		return;
	}
	
	else if (strcmp(inst->op, "J") == 0) {
		if (inst->valid == 0) {
			printf("Invalid Instruction.\n");
			return;
		}
		jump(*inst, temp);
		return;
	}

	else if (strcmp(inst->op, "C") == 0) {
		if (inst->valid == 0) {
			printf("Invalid Instruction.\n");
			return;
		}
		compare(*inst, temp);
		return;
	}
	
	else if (strcmp(inst->op, "BEQ") == 0) {
		if (inst->valid == 0) {
			printf("Invalid Instruction.\n");
			return;
		}
		beq(*inst, temp);
		return;
	}

	else if (strcmp(inst->op, "BNE") == 0) {
		if (inst->valid == 0) {
			printf("Invalid Instruction.\n");
			return;
		}
		bne(*inst, temp);
		return;
	}

	else if (strcmp(inst->op, "H") == 0) {
		if (inst->valid == 0) {
			printf("Invalid Instruction.\n");
			return;
		}
		printf("%s\n", temp.op);
		printf("<Halt : Program Halted.>\n");
		pc = inst_cnt;
		//exit(0);
		return;
	}

	else {
		printf("Invalid Instruction : Wrong Instruction (%s)\n", inst->op);
		pc++;
	}
}


// addition instruction
void add(inst_reg inst, temp_Memory temp) {
	// 피연산자가 모두 레지스터 번호
	if (inst.isOp1 == 0 && inst.isOp2 == 0) {
		R[0] = R[inst.operand1] + R[inst.operand2];
		printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
		printf("R0 : %d = %d + %d\n", R[0], R[inst.operand1], R[inst.operand2]);
	}
	// 피연산자 1이 레지스터 번호이고 피연산자 2가 상수
	else if (inst.isOp1 == 0 && inst.isOp2 == 1) {
		R[0] = R[inst.operand1] + inst.operand2;
		printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
		printf("R0 : %d = %d + %d\n", R[0], R[inst.operand1], inst.operand2);
	}
	// 피연산자 1이 상수고 피연산자 2가 레지스터 번호
	else if (inst.isOp1 == 1 && inst.isOp2 == 0) {
		R[0] = inst.operand1 + R[inst.operand2];
		printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
		printf("R0 : %d = %d + %d\n", R[0], inst.operand1, R[inst.operand2]);
	}
	// 피연산자가 모두 상수
	else if (inst.isOp1 == 1 && inst.isOp2 == 1) {
		R[0] = inst.operand1 + inst.operand2;
		printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
		printf("R0 : %d = %d + %d\n", R[0], inst.operand1, inst.operand2);
	}
	// 예외처리) 피연산자 형식이 0 또는 1로 저장되지 않은 경우
	else {
		printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
		printf("Error : Operand types are invalid.\n");
		pc++;
		return;
	}
	pc++;
	return;
}


// subtraction instruction
void sub(inst_reg inst, temp_Memory temp) {
	// 피연산자가 모두 레지스터 번호
	if (inst.isOp1 == 0 && inst.isOp2 == 0) {
		R[0] = R[inst.operand1] - R[inst.operand2];
		printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
		printf("R0 : %d = %d - %d\n", R[0], R[inst.operand1], R[inst.operand2]);
	}
	// 피연산자 1이 레지스터 번호이고 피연산자 2가 상수
	else if (inst.isOp1 == 0 && inst.isOp2 == 1) {
		R[0] = R[inst.operand1] - inst.operand2;
		printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
		printf("R0 : %d = %d - %d\n", R[0], R[inst.operand1], inst.operand2);
	}
	// 피연산자 1이 상수고 피연산자 2가 레지스터 번호
	else if (inst.isOp1 == 1 && inst.isOp2 == 0) {
		R[0] = inst.operand1 - R[inst.operand2];
		printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
		printf("R0 : %d = %d - %d\n", R[0], inst.operand1, R[inst.operand2]);
	}
	// 피연산자가 모두 상수
	else if (inst.isOp1 == 1 && inst.isOp2 == 1) {
		R[0] = inst.operand1 - inst.operand2;
		printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
		printf("R0 : %d = %d - %d\n", R[0], inst.operand1, inst.operand2);
	}
	// 예외처리) 피연산자 형식이 0 또는 1로 저장되지 않은 경우
	else {
		printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
		printf("Error : Operand types are invalid.\n");
		pc++;
		return;
	}
	pc++;
	return;
}


// multiplication instruction
void mul(inst_reg inst, temp_Memory temp) {
	// 피연산자가 모두 레지스터 번호
	if (inst.isOp1 == 0 && inst.isOp2 == 0) {
		R[0] = R[inst.operand1] * R[inst.operand2];
		printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
		printf("R0 : %d = %d * %d\n", R[0], R[inst.operand1], R[inst.operand2]);
	}
	// 피연산자 1이 레지스터 번호이고 피연산자 2가 상수
	else if (inst.isOp1 == 0 && inst.isOp2 == 1) {
		R[0] = R[inst.operand1] * inst.operand2;
		printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
		printf("R0 : %d = %d * %d\n", R[0], R[inst.operand1], inst.operand2);
	}
	// 피연산자 1이 상수고 피연산자 2가 레지스터 번호
	else if (inst.isOp1 == 1 && inst.isOp2 == 0) {
		R[0] = inst.operand1 * R[inst.operand2];
		printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
		printf("R0 : %d = %d * %d\n", R[0], inst.operand1, R[inst.operand2]);
	}
	// 피연산자가 모두 상수
	else if (inst.isOp1 == 1 && inst.isOp2 == 1) {
		R[0] = inst.operand1 * inst.operand2;
		printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
		printf("R0 : %d = %d * %d\n", R[0], inst.operand1, inst.operand2);
	}
	// 예외처리) 피연산자 형식이 0 또는 1로 저장되지 않은 경우
	else {
		printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
		printf("Error : Operand types are invalid.\n");
		pc++;
		return;
	}
	pc++;
	return;
}


// division instruction
void divi(inst_reg inst, temp_Memory temp) {
	// 피연산자가 모두 레지스터 번호
	if (inst.isOp1 == 0 && inst.isOp2 == 0) {
		if (R[inst.operand2] == 0) {
			printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
			printf("Invalid : Division by zero (R[%d] = 0)\n");
			pc++;
			return;
		}
		R[0] = R[inst.operand1] / R[inst.operand2];
		printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
		printf("R0 : %d = %d / %d\n", R[0], R[inst.operand1], R[inst.operand2]);
	}
	// 피연산자 1이 레지스터 번호이고 피연산자 2가 상수
	else if (inst.isOp1 == 0 && inst.isOp2 == 1) {
		R[0] = R[inst.operand1] / inst.operand2;
		printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
		printf("R0 : %d = %d / %d\n", R[0], R[inst.operand1], inst.operand2);
	}
	// 피연산자 1이 상수고 피연산자 2가 레지스터 번호
	else if (inst.isOp1 == 1 && inst.isOp2 == 0) {
		if (R[inst.operand2] == 0) {
			printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
			printf("Invalid : Division by zero (R[%d] = 0)\n", inst.operand2);
			pc++;
			return;
		}
		R[0] = inst.operand1 / R[inst.operand2];
		printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
		printf("R0 : %d = %d / %d\n", R[0], inst.operand1, R[inst.operand2]);
	}
	// 피연산자가 모두 상수
	else if (inst.isOp1 == 1 && inst.isOp2 == 1) {
		R[0] = inst.operand1 / inst.operand2;
		printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
		printf("R0 : %d = %d / %d\n", R[0], inst.operand1, inst.operand2);
	}
	// 예외처리) 피연산자 형식이 0 또는 1로 저장되지 않은 경우
	else {
		printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
		printf("Error : Operand types are invalid.\n");
		pc++;
		return;
	}
	pc++;
	return;
}


// move(register to register) instruction
void mov(inst_reg inst, temp_Memory temp) {
	if (inst.isOp1 == 0 && inst.isOp2 == 0) {
		R[inst.operand1] = R[inst.operand2];
		printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
		printf("R%d <- R%d : %d\n", inst.operand1, inst.operand2, R[inst.operand1]);
	}
	else {
		printf("Wrong MI instruction\n");
		pc++;
		return;
	}
	pc++;
	return;
}


// move immidiate instruction
void movi(inst_reg inst, temp_Memory temp) {
	if (inst.isOp1 == 0 && inst.isOp2 == 1) {
		R[inst.operand1] = inst.operand2;
		printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
		printf("R%d <- %d\n", inst.operand1, inst.operand2);
	}
	else {
		printf("Wrong MI instruction\n");
		pc++;
		return;
	}
	pc++;
	return;
}


// compare instruction
void compare(inst_reg inst, temp_Memory temp) {
	if (inst.isOp1 == 0 && inst.isOp2 == 0) {
		if (R[inst.operand1] == R[inst.operand2]) {
			R[0] = 0;
			printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
			printf("R0 : %d <- %d = %d\n", R[0], R[inst.operand1], R[inst.operand2]);
		}
		else if (R[inst.operand1] > R[inst.operand2]) {
			R[0] = 1;
			printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
			printf("R0 : %d <- %d = %d\n", R[0], R[inst.operand1], R[inst.operand2]);
		}
		else { 
			R[0] = -1;
			printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
			printf("R0 : %d <- %d < %d\n", R[0], R[inst.operand1], R[inst.operand2]);
		}
	}
	else if (inst.isOp1 == 0 && inst.isOp2 == 1) {
		if (R[inst.operand1] == inst.operand2) { 
			R[0] = 0; 
			printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
			printf("R0 : %d <- %d = %d\n", R[0], R[inst.operand1], inst.operand2);
		}
		else if (R[inst.operand1] > inst.operand2) {
			R[0] = 1;
			printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
			printf("R0 : %d <- %d = %d\n", R[0], R[inst.operand1], R[inst.operand2]);
		}
		else { 
			R[0] = -1; 
			printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
			printf("R0 : %d <- %d < %d\n", R[0], R[inst.operand1], inst.operand2);
		}
	}
	else if (inst.isOp1 == 1 && inst.isOp2 == 0) {
		if (inst.operand1 == R[inst.operand2]) { 
			R[0] = 0; 
			printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
			printf("R0 : %d <- %d = %d\n", R[0], inst.operand1, R[inst.operand2]);
		}
		else if (inst.operand1 > R[inst.operand2]) {
			R[0] = 1;
			printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
			printf("R0 : %d <- %d = %d\n", R[0], R[inst.operand1], R[inst.operand2]);
		}
		else { 
			R[0] = -1;
			printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
			printf("R0 : %d <- %d < %d\n", R[0], inst.operand1, R[inst.operand2]);
		}
	}
	else {
		if (inst.operand1 == inst.operand2) { 
			R[0] = 0;
			printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
			printf("R0 : %d <- %d = %d\n", R[0], inst.operand1, inst.operand2);
		}
		else if (inst.operand1 > inst.operand2) {
			R[0] = 1;
			printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
			printf("R0 : %d <- %d = %d\n", R[0], R[inst.operand1], R[inst.operand2]);
		}
		else {
			R[0] = -1;
			printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
			printf("R0 : %d <- %d < %d\n", R[0], inst.operand1, inst.operand2);
		}
	}
	pc++;
	return;
}


// jump instruction
void jump(inst_reg inst, temp_Memory temp) {
	if (inst.operand1 < inst_cnt) { // 피연산자가 총 명령어 인덱스보다 작아야 jump 명령어 수행 가능]
		if (inst.isOp1 == 0) { // operand1이 레지스터 형식일 때
			pc = R[inst.operand1];
		}
		else if (inst.isOp1 == 1) { // operand1이 상수 형식일 때
			pc = inst.operand1;
		}
		printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
		printf("Jump to instruction : %d\n", pc);
	}
	else {
		printf("Invalid jump target!\n");
		pc++;
	}
}


// branch equal instruction
void beq(inst_reg inst, temp_Memory temp) {
	if (inst.operand1 < inst_cnt) {
		if (R[0] == 0) {
			if (inst.isOp1 == 0) // operand1이 레지스터 형식일 때
				pc = R[inst.operand1];
			else // operand1이 상수 형식일 때
				pc = inst.operand1;
			printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
			printf("BEQ: Jump to instruction %d (R0 == 0)\n", pc);
		}
		else {
			pc++;
			printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
			printf("BEQ: Jump to instruction %d (R0 == 0)\n", pc);
		}
	}
	else {
		printf("Invalid Jump target Or Invalid Instruction");
		pc++;
	}
	return;
}


// branch not equal instruction
void bne(inst_reg inst, temp_Memory temp) {
	if (inst.operand1 < inst_cnt) {
		if (R[0] != 0) {
			if (inst.isOp1 == 0) // operand1이 레지스터 형식일 때
				pc = R[inst.operand1];
			else  // operand1이 상수 형식일 때
				pc = inst.operand1;
			printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
			printf("BNE: Jump to instruction %d (R0 == 0)\n", pc);
		}
		else {
			pc++;
			printf("%s %s %s\n", temp.op, temp.operand1, temp.operand2);
			printf("BNE: Jump to instruction %d (R0 == 0)\n", pc);
		}
	}
	else {
		printf("Invalid Jump target Or Invalid Instruction");
		pc++;
	}
	return;
}