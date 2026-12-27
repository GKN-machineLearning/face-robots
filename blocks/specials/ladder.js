"use strict";
//Ladder////////////////////////////////

Ladder.prototype = new Block();     
Ladder.prototype.constructor=Ladder; 


function Ladder(type, ownerGrid, ownerImage,  owner, myX, myY, offsetX, offsetY, pointX, pointY){
	this.usePoints = true;
	Block.prototype.setup.call(this, type, ownerGrid, ownerImage,  owner, myX, myY, offsetX, offsetY, pointX, pointY);
	this.special = true;
	this.isBase = false;
	this.flyAwayRetries = 5;
	this.maxFlyDistance = 15;
	
	this.climbX = NaN;
	this.climbY = NaN;
	this.resistance = uberSpecialResistance;
	if(this.owner != null)
		owner.ladders.push(this);
}

Ladder.prototype.flipOwner = function(){
	//8670
	
	var oldX = this.owner.myX;
	var oldY = this.owner.myY;
	this.owner.myX = this.owner.newX;  
	this.owner.myY = this.owner.newY;
	
		
 	var oldLadderX = this.myX;
 	var oldLadderY = this.myY;

	this.owner.flip(this.owner.movX, this.owner.movY);
	
	this.owner.myX -= (this.myX - oldLadderX); //ladder's absolute position - target 
	this.owner.myY -= (this.myY - oldLadderY); 



	//flip back if no room to climb
	this.owner.climbingBlocked = this.owner.quickOverlapCheck();
	if(this.owner.climbingBlocked && !this.owner.justClimbedIn)
		this.owner.flip(-this.owner.movX, -this.owner.movY);
	
	
	this.owner.newX = this.owner.myX;
	this.owner.newY = this.owner.myY;
		
	this.owner.myX = oldX;
	this.owner.myY = oldY;

	this.destX = 0;
	this.destY = 0;
	
	
}



Ladder.prototype.clearAway = function(explode){
	//so owner updates speed
	if(this.owner != null)
		this.owner.deleteLadder(this);
	Block.prototype.clearAway.call(this, explode);
}

Ladder.prototype.confirmClimb = function(){
	console.log("climbing");
	
		//get position of next empty space
		var destX = this.climbX;
		var destY = this.climbY;
		var leftGrid = false;
		var other = this.owner.getOtherRobot();
		
		if(this.owner.possiblyLeaveGridLadder(destX, destY, this.owner.movX, this.owner.movY)){
				destX += this.owner.movX * Math.round(Math.myRandom(2,10) + this.owner.gridSize);
				destY += this.owner.movY * Math.round(Math.myRandom(2,10) + this.owner.gridSize);
				leftGrid = true;
		}
		else{
			
			//so don't get exception due to starting off grid (will only happen when entered new arena)
			destX = Math.min(Math.max(0, destX), numPiecesX - 1)
			destY = Math.min(Math.max(0, destY), numPiecesY - 1)

				while(
					
					(gameGrid[destX][destY] != undefined && gameGrid[destX][destY] != 1 && !gameGrid[destX][destY].isAddPlace)
				            || other.onMe(destX - other.myX,destY - other.myY)
				
				){
					destX += this.owner.movX;
					destY += this.owner.movY;
					if(this.owner.possiblyLeaveGridLadder(destX, destY, this.owner.movX, this.owner.movY)){
						destX += this.owner.movX * Math.round(Math.myRandom(2,10) + this.owner.gridSize);
						destY += this.owner.movY * Math.round(Math.myRandom(2,10) + this.owner.gridSize);
						leftGrid = true;
						break;
					}
					
				}
		}

		//so ladder still overlaps
		destX -= this.owner.movX;
		destY -= this.owner.movY;


		//this.owner.myX - + (distance ladder had to move)		
		this.owner.newX = this.owner.myX + (destX - this.climbX);
		this.owner.newY = this.owner.myY + (destY - this.climbY);
		
		this.destX = destX;
		this.destY = destY;
		
		//climbX/climbY = absolute location of ladder
		this.climbX = NaN;
		this.climbY = NaN;
		if(!leftGrid)
			this.flipOwner();
			
		this.owner.hasLeftGrid = leftGrid;
}



Ladder.prototype.ladderContactWall = function(otherBlock, otherX, otherY, modified){
	
	if(otherBlock != null){
		if(otherBlock.isWeapon == true ) //can't climb over weapon
			return false;
		
		otherX = otherBlock.myX;
		otherY = otherBlock.myY;
		
		if(otherBlock.owner != undefined){
			otherX = otherBlock.owner.myX + otherX;
			otherY = otherBlock.owner.myY + otherY;
		}
		
		this.owner.ladderContacted();
	
	}
	
	if(otherX == this.climbX + this.pointX && otherY == this.climbY + this.pointY){
		this.owner.climbing = this;
	}
	else if(otherBlock != null){
		this.climbX = otherX;
		this.climbY = otherY;
		modified.push(this);
	}
	else{
		this.climbX = NaN;
		this.climbY = NaN;
	}
	return(true);

}


Ladder.prototype.resetLadder = function(){
	if( !(gameGrid[this.owner.myX + this.myX][this.owner.myY + this.myY] == 1 || gameGrid[this.owner.myX + this.myX][this.owner.myY + this.myY].isAddPlace)  ){
		
		this.climbX = this.owner.myX + this.myX;
		this.climbY = this.owner.myY + this.myY;

	}
	else{
		this.climbX = NaN;
		this.climbY = NaN;
	}
}
