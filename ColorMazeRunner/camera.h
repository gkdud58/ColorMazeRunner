#pragma once

#include <gl/glm/glm.hpp>

struct GLFWwindow;

//--- 1인칭 카메라 (플레이어의 눈)
//--- yaw/pitch 두 각도로 바라보는 방향을 정하고, 위치는 WASD로 바닥과 평행하게 움직인다.
class Camera {
public:
	glm::vec3 position;      //--- 카메라(눈) 위치
	float yaw;               //--- 좌우 회전 각도(도). -90이면 -z 방향을 바라봄
	float pitch;             //--- 상하 회전 각도(도). 위아래로 뒤집히지 않게 ±89로 제한
	float fov;               //--- 시야각(도). 2단계 우클릭 줌에서 이 값을 줄이면 확대됨

	float moveSpeed;         //--- 초당 이동 거리 (걷기)
	float sprintMultiplier;  //--- Shift 누르고 달릴 때 걷기 속도의 몇 배
	bool isSprinting;        //--- 지금 달리는 중인지 (총 흔들기, 스태미나 등에서 참고용)
	float mouseSensitivity;  //--- 마우스 1픽셀당 회전 각도(도)

	// 헤드밥
	float bobPhase;
	float bobBlend;
	float bobVerticalAmount;
	float bobHorizontalAmount;

	// 점프 (Space)
	float groundHeight;      //--- 바닥에 서 있을 때 눈 높이 (시작 위치의 y)
	float verticalVelocity;  //--- 위아래 속도 (+면 올라가는 중)
	bool onGround;           //--- 땅에 붙어 있는지 (공중에선 다시 점프 못 함)
	float jumpSpeed;         //--- 점프 순간 위로 튀는 속도
	float gravity;           //--- 아래로 당기는 힘 (클수록 빨리 떨어짐)

	// 관리자 모드 (M): 날아다니기 + 빠른 이동 + 벽 통과
	bool adminMode;
	float adminSpeed;        //--- 관리자 모드 이동 속도 (Shift 누르면 2배)

	//--- 충돌 검사 함수 (2단계에서 연결). 그 위치로 가면 안 되면 true를 돌려준다.
	//--- nullptr이면 충돌 검사 없이 자유롭게 이동
	bool (*isBlocked)(const glm::vec3& pos);

	Camera(const glm::vec3& startPos, float startYaw = -90.0f);

	glm::vec3 front() const;      //--- 바라보는 방향 (총알 발사 방향으로도 사용)
	glm::vec3 flatFront() const;  //--- 바닥과 평행한 앞 방향 (이동용: 위를 봐도 날아가지 않게)
	glm::vec3 right() const;      //--- 오른쪽 방향

	glm::mat4 viewMatrix() const;
	glm::mat4 projectionMatrix(float aspect) const;

	void processMouse(float dx, float dy);              //--- 마우스 이동량으로 시점 회전
	void processKeyboard(GLFWwindow* window, float dt);  //--- WASD 이동, Shift 달리기, Space 점프
	void processJump(GLFWwindow* window, float dt);      //--- Space 점프 + 중력 (processKeyboard 안에서 호출됨)
	void processFly(GLFWwindow* window, float dt);       //--- 관리자 모드 비행 (processKeyboard 안에서 호출됨)
	void toggleAdminMode();                              //--- M 키: 관리자 모드 켜기/끄기
};